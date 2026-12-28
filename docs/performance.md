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

No new scheduling or algorithm changes apply to the OS handoff, account and controller services, sound, version checks or the game itself. Those paths need separate evidence. The 48-cover cache, icon upload budget and 256 KiB cache writer remain bounded as described in [architecture](architecture.md#stress-and-regression-checks).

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
