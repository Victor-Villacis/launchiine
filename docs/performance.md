# How library size affects Launchiine

Watch the first frame, first successful scan, first details batch and first USB game separately. These events can be seconds apart. Open **ZL → Library and layout → Diagnostics → Frame timing and CPU** after navigating. Take a fresh snapshot after a few seconds of idle time, then repeat while changing pages.

The [WUT core API](https://github.com/devkitPro/wut/blob/master/include/coreinit/core.h) describes three cores on retail hardware and core 1 as the main core. The menu keeps the existing GX2 affinity and logs the actual core, core count and TV dimensions. It leaves memory, clocks and thread priorities alone. [Nintendo lists USB 2.0](https://www.nintendo.com/en-gb/Wii-U/Hardware-Features/Specifications/Specifications-664742.html) on the console. A USB 3 enclosure still needs a physical startup and read test.

## Where the work goes

Here N counts titles, M counts matches, F counts folders and P counts nonempty pending pages. Costs assume bounded search strings. The same code handles libraries above and below 300 icons.

| Operation | Implementation and limits |
| --- | --- |
| Change focus during discovery | Binary-search the sorted ID slots, then visit the nearest nonempty page using the map lower bound and its predecessor. O(log N + log P) per job, including tie handling. With a fixed layout, draining the queue under constant focus changes takes O(N log N) in place of repeated sorts costing up to O(N² log N). An actual order change still rebuilds the pending pages. |
| Search, Best and A–Z | Build one O(N log N) name index on membership or name changes. Score each title once. Stable buckets preserve rank, system priority and ID ties. A–Z only needs buckets within identical names. Expected O(N + M) per query with the title hash table. Hash collisions and longer names cost extra. General substring search still needs to examine titles. |
| Open a folder | Copy the indexed members in O(log F + K) for K entries. The additional stored ID per tile and per-folder capacity trade memory for less work. Applying a saved custom order is separate. |
| Navigate and fetch posters | Directional movement in the classic and cover grid computes a slot in O(1). Check the ID before reusing the slot. Arbitrary ID jumps still scan once. Page choice for prefetch uses that same compact slot. A changed page checks up to 45 IDs in the catalog map. The selected cover stays ahead of adjacent pages. |
| Match Wii and GameCube names | Index the rarest words of unresolved names. For n tokens a 0.75 score allows at most floor(n/4) missing occurrences. Looking up floor(n/4)+1 occurrences is sufficient to retain every possible winner. The subtitle bonus requires every token. Keep the original scorer and regional tie rules. Building the index costs O(T log T) for T tokens. Each catalog word costs O(log T) plus the matching candidates. Common tokens can still produce an exhaustive scan. Below eight titles or above the 32,768-token limit, scan directly. |
| Read the catalog | Bound the reverse search for a nested opening tag to the current record. Earlier XML in a 128 KiB chunk is irrelevant. Keep the existing split-tag and damaged-record recovery. |
| Sample a frame | Record in O(1) without allocation. Only a requested snapshot sorts a private copy of at most 300 values. P95 and P99 use nearest rank. A 16,667 µs budget is a comparison point for a 60 Hz display. The measurement excludes VSync and deferred deletion. |

These library benchmarks exclude the OS handoff, accounts, controller services, audio and version checks. Those paths need separate evidence. The 48-cover cache, icon upload budget and 256 KiB cache writer remain bounded as described in [architecture](architecture.md#stress-and-regression-checks).

## Reproduce the comparison

Run the sanitizer suites first. Run the optimized host samples without sanitizers. For before/after measurements, build the same fixtures against both header sets. Use the same compiler and machine. Close competing workloads where possible.

```sh
CXX=clang++ tests/run.sh
CXX=clang++ tests/run.sh scaling
CXX=clang++ tests/run.sh cache_benchmark
```

For the previous algorithms, export `src` from commit `3d9c3fc` into a temporary directory with `git archive`. Compile the current `tests/load_order_benchmark.cpp`, `tests/picker_benchmark.cpp` and `tests/stream_benchmark.cpp` against that directory's `src` using C++17, `-O2` and `-DLEGACY_PICKER`. The separate matching benchmark compares both algorithms in one run. Any change to ordering checksums or accepted name scores needs investigation before timing comparisons.

### Example measurements

One Apple Silicon Mac run with optimized Clang, synthetic data and background load. Values are medians. The picker and scheduler produced the same 30 ordering checksums. These timings isolate individual operations. They exclude disk I/O and graphics.

| Workload | Previous | Updated |
| --- | ---: | ---: |
| A–Z search, 180 entries | 26.14 µs | 5.00 µs |
| A–Z search, 4,096 entries | 3,185.40 µs | 93.10 µs |
| Near-end slot movement, 4,096 entries | 2,517.6 ns | 9.9 ns |
| Drain 181 jobs, focus changes every job | 476.10 µs | 13.05 µs |
| Drain 999 jobs, focus changes every job | 21.03 ms | 0.117 ms |
| Match 180 names against 4,096 tokenized records | 18.55 ms | 1.43 ms |
| Parse 4,096 short records in 128 KiB chunks | 146.69 ms | 1.20 ms |

Tradeoffs matter. In that run the no-layout fallback for 181 jobs took 2.13 µs versus 1.86 µs before. The 1,024-title rebuild measured 146.4 µs versus 144.6 µs. Fixed-focus results varied across runs. Compare at more than one size, and use the [Cemu workload](cemu.md#stress-the-live-menu) for integrated behavior. In two isolated Cemu 2.6 profiles with the same synthetic 999-title workload, the mean of 24 dense A–Z switches fell from 3.591 to 0.745 ms. The instrumented baseline and updated builds each rendered 3,000 measured frames. Frames exceeding 16,667 µs fell from 24 to 18. The worst updated frame still took 107.4 ms. First dialog opening took 79.2 ms and the median of the other 39 openings was 2.0 ms. Different background load and cache state limit the comparison. The emulator's single-core recompiler cannot measure retail multicore scheduling.

Repeat the [hardware checklist](usb-startup.md) before drawing conclusions about the retail console, external storage latency or memory bandwidth.

## Cover, search and plaza checks after PR 22

These measurements compare the same inputs with commit `878a8f9` on one Apple Silicon Mac. They isolate CPU work in optimized Clang builds. They do not measure Wii U memory bandwidth or frame rate.

| Median host work | Before | After |
| --- | ---: | ---: |
| Rebuild and drain a 45-cover window, all hits | 8.17 µs | 2.09 µs |
| Select within a 15-cover page | 188 ns | 30 ns |
| Select the oldest of 48 covers every time | 17 ns | 27 ns |
| Open All Games with no filters, 14,039 records | 102.5 µs | 2.0 µs |
| Unmatched six-digit query | 978 µs | 586 µs |
| Sample 31 animated visitors, after initialization | 960 ns | 290 ns |

* Run `CXX=clang++ tests/run.sh scaling` for the cover timings. For comparison compile the same `tests/cover_queue_benchmark.cpp` against the earlier `src` headers with C++17 and `-O2`. The ready cache uses the [LRU cache](https://leetcode.com/problems/lru-cache/) combination of a hash index and list. Indexing adds up to 48 short keys and iterators. It trades a slower best case for faster page traversal. Ready lookups take expected O(1) time. Negative lookups still use an ordered map. No lock covers network transfers or texture uploads.
* The artwork worker uses a [circuit breaker](https://learn.microsoft.com/en-us/azure/architecture/patterns/circuit-breaker) for the shared artwork host. After two transport failures it uses local covers and defers new transfers for 60 seconds. A later selection, prefetch or manual refresh can retry. No retry timer wakes an idle worker. `tests/run.sh catalog` checks cancellation, a stalled response after headers, failed curl setup, a 45-title outage, disk priority and recovery.
* The offline comparison used 13,039 catalog entries including 139 installer records, plus 1,000 synthetic live entries. Across 854 queries in each of three scopes, all 2,562 result sets and spelling flags matched. Ranking changed in 181 lists. A blank, unfiltered scope still copies or generates result IDs in O(N) time. A six-digit miss skips spelling correction. Ordinary text and filtered queries still scan eligible rows.
* Plaza motion stores 10,080 bytes shared between displays, allocated statically and initialized on first use. First sampling rose from about 2 to 25 µs on the host. The comparison checked all 38 paths at 3,600 ticks with identical poses on that compiler. The table does not change the number of sprites drawn.
* The [dead-code review](https://refactoring.guru/smells/dead-code) removed the uncalled folder-pruning path and the redundant second owner of sound effects. Test the effect lifecycle with `tests/run.sh audio`. A mixer that cannot drain keeps its objects until process exit.

### Integrated checks in Cemu 2.6

On an M1 Pro, the two-window Market Day smoke test reached the Classic grid at 637 ms with 300 synthetic titles. We visually checked Fixture 300 on both displays. For repeatable timing we used one emulator window, a 300-title Classic library, Lantern Lane, fast startup, motion and both audio channels muted at the host. Both builds completed the two simulated foreground returns, menu cancellation, deliberate launch refusal and normal test exit.

| Build and cache | Interactive grid | Idle FPS | Navigation FPS | Dialog FPS | Offline cover connection failures |
| --- | ---: | ---: | ---: | ---: | ---: |
| PR 22 cold | 1,073 ms | 59.1 | 55.5 | 55.9 | 75 |
| Candidate cold | 645 ms | 60.3 | 60.1 | 56.6 | 2 |
| PR 22 warm | 609 ms | 60.1 | 60.1 | 57.3 | 75 |
| Candidate warm | 665 ms | 55.5 | 60.1 | 56.6 | 2 |

Each row is one run. The idle and navigation windows span 60 intervals each and dialogs span 80. Host load and first-use costs can dominate these short windows. Warm startup and idle cadence varied, and the candidate's first dialog still took about 100 ms. There is no consistent overall startup win. The offline counts exclude one failed metadata request per run.

In the separate 999-title Covers workload, ten 300-interval windows averaged 59.9–60.1 FPS. It verified 400 display swaps, 40 dialog cycles, 80 query changes and 200 jumps. All 3,000 measured pre-VSync workloads fit within 16,667 µs. Elapsed time exceeded 20 ms in 33 intervals. Setup and the initial probe were outside those windows and included a 227 ms frame. The ten samples each held 38 image references and eight occupied effect slots. This checks for growth in those resources only.

With both emulator windows open, an initial baseline run under compile load timed out. The candidate completed two foreground returns in a separate run but measured only 3.5 FPS in navigation. During a stall the host graphics thread waited in `CAMetalLayer nextDrawable` through MoltenVK. Requesting [triple buffering](https://github.com/cemu-project/Cemu/blob/v2.6/src/gui/GeneralSettings2.cpp#L1381-L1387) still produced long waits. Use [one-window timing](cemu.md#prepare-a-separate-profile) to isolate this host issue and keep a two-window smoke test. Retail USB timing, audible output, and real game exits need hardware validation.
