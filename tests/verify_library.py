#!/usr/bin/env python3
"""Validate a single offline library run from an existing Cemu log."""

import argparse
from pathlib import Path
import re

FAILURE = re.compile(
    r"Universal test FAIL|Launch preparation took|Launch failed|Error: signal|Crashlog|"
    r"Unhandled exception|uncaught exception|Abort trap|segmentation fault|Cannot start or join|"
    r"Audio frame still running|Audio callback (?:unavailable|removal failed)|"
    r"AXFreeVoice\(\) called on free voice", re.IGNORECASE)
BEGIN = "Universal test begin"
LOADED = re.compile(r"Universal test loaded records=([0-9]+) installers=([0-9]+) live=([0-9]+)")
RESULT = re.compile(r"Universal results scope=([012]) hits=([0-9]+) us=([0-9]+)")
FRAMES = re.compile(r"Search frames count=(\d+) fps_x10=(\d+) p95_us=(\d+) peak_us=(\d+) cpu_p95_us=(\d+)")
SCREENS = ("grid", "sources", "installed", "installed-next", "sources-other", "systems", "nes",
           "details", "poster", "details-back", "nes-back", "systems-back", "sources-sd", "grid-back")
SCREEN = re.compile(r"Shelf screen=([a-z-]+) total=([0-9]+) focus=([0-9]+)")
COMPLETE = "Universal test PASS pages=2 detail=1 wishlist=2 query=3 package=1 poster=1 cancel=1 emulators=2 vc=1 profiles=1 plugins=1"
SHUTDOWN = ("Menu workers stopped in ", "Main application stopped", "coreinit.exit(")


def verify(lines, full=False, expected_live=None, frames=None, shelf_frames=None):
    """Return counts and timings. Never echo a query, title or unexpected log line."""
    if isinstance(lines, str):
        lines = lines.splitlines()
    started = done = measured = False
    stopped = 0
    loaded = None
    samples = []
    screens = 0
    timed_shelves = False
    for line in lines:
        if FAILURE.search(line):
            raise ValueError("Search run failed, attempted a launch or reported a crash or audio error")
        # Accept plain events, Cemu timestamps and the launcher's source prefix.
        message = re.sub(r"^(?:\[[^\]]*\]\s*)+", "", line.strip())
        message = re.split(r"@L[0-9]+:\s*", message, maxsplit=1)[-1]
        if message.startswith("Shelf "):
            if not measured or done or timed_shelves:
                raise ValueError("Misplaced folder event")
            screen = SCREEN.fullmatch(message)
            if screen and screens < len(SCREENS):
                name, total, focus = screen.groups()
                if name != SCREENS[screens] or int(focus) >= max(1, int(total)):
                    raise ValueError("Invalid folder order or focus")
                screens += 1
            else:
                report = FRAMES.fullmatch(message.replace("Shelf frames", "Search frames", 1))
                if not report or screens != len(SCREENS):
                    raise ValueError("Incomplete folder traversal")
                count, rate, p95, peak, cpu = map(int, report.groups())
                if count != 300 or not rate or not 0 < p95 <= peak or not cpu:
                    raise ValueError("Invalid folder sample")
                timed_shelves = True
                if shelf_frames is not None:
                    shelf_frames.append((count, rate, p95, peak, cpu))
        elif message.startswith("Search frames"):
            report = FRAMES.fullmatch(message)
            if not report or measured or done or len(samples) != 6:
                raise ValueError("Invalid or misplaced frame sample")
            count, rate, p95, peak, cpu = map(int, report.groups())
            if count != 300 or not rate or not 0 < p95 <= peak or not cpu:
                raise ValueError("Incomplete frame sample")
            measured = True
            if frames is not None:
                frames.append((count, rate, p95, peak, cpu))
        elif message.startswith("Universal "):
            result = RESULT.fullmatch(message)
            summary = LOADED.fullmatch(message)
            if message == BEGIN and not started:
                started = True
            elif summary and started and not loaded:
                loaded = tuple(map(int, summary.groups()))
                records, installers, live = loaded
                if not records or max(installers, live) > records:
                    raise ValueError("Inconsistent library counts")
                if expected_live is not None and live != expected_live:
                    raise ValueError("Incomplete synthetic library")
                if full and (records != 13039 + live or installers != 139 or not 30 <= live <= 1000):
                    raise ValueError("Incomplete full library or live title list")
            elif result and loaded and not done:
                scope, hits, elapsed = map(int, result.groups())
                if len(samples) >= 6 or scope != min(len(samples), 2):
                    raise ValueError("Missing, repeated or out-of-order search scope")
                expected = (live, installers, records)[scope]
                if (not 0 < hits <= expected or (len(samples) < 3 and hits != expected)
                        or (len(samples) == 5 and hits != 1)):
                    raise ValueError("Unexpected search result count")
                samples.append((scope, hits, elapsed))
            elif message == COMPLETE and measured and not done:
                if (screens or shelf_frames is not None) and not timed_shelves:
                    raise ValueError("Missing folder timing or outdated test build")
                done = True
            else:
                raise ValueError("Unexpected library event or non-aggregate instrumentation")
        elif any(marker in message for marker in SHUTDOWN):
            if not done or stopped >= len(SHUTDOWN) or SHUTDOWN[stopped] not in message:
                raise ValueError("Unexpected or out-of-order menu shutdown")
            if stopped == 1 and message != "Main application stopped (0)":
                raise ValueError("Menu exited unsuccessfully")
            if stopped == 2 and not message.endswith("coreinit.exit(0)"):
                raise ValueError("RPX exited unsuccessfully")
            stopped += 1
    if stopped != len(SHUTDOWN):
        raise ValueError("Incomplete library workload or missing clean exit")
    return loaded, samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="Cemu log.txt from the isolated library test")
    parser.add_argument("--full", action="store_true", help="Require the full catalog and 139 installers")
    parser.add_argument("--count", type=int, help="Expected number of simulated installed titles")
    parser.add_argument("--shelves", action="store_true", help="Require all folder screens and report return-trip timings")
    args = parser.parse_args()
    try:
        with args.log.open(encoding="utf-8", errors="replace") as stream:
            frames = []
            shelves = [] if args.shelves else None
            (records, installers, live), samples = verify(stream, args.full, args.count, frames, shelves)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"Library verification failed. {exc}\n")
    count, rate, p95, peak, cpu = frames[0]
    print(f"{count} frames, {rate / 10:.1f} FPS, interval P95 {p95} us, peak {peak} us, CPU P95 {cpu} us")
    if shelves:
        count, rate, p95, peak, cpu = shelves[0]
        print(f"Folders {count} frames, {rate / 10:.1f} FPS, interval P95 {p95} us, peak {peak} us, CPU P95 {cpu} us")
    for scope, hits, elapsed in samples:
        print(f"Scope {scope} returned {hits} results in {elapsed} us")
    print(f"Library PASS with {records} records, {installers} installers, {live} live titles and a clean exit.")


if __name__ == "__main__":
    main()
