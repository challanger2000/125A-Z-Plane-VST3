# Original-first timeline research — 2026-12-01

Research only. P022 remains blocked; P023 remains a separate experiment, not an accepted correction. No product code or build changes.

The original filter processing uses a configured internal processing quantum, control smoothing before target generation, coefficient interpolation across the quantum, and separate histories per voice. The existing fixed 32-sample policy and transformed-state interpolation are not demonstrated original behavior.

Private executed original routine comparisons: 2,200 paired cases across 55 filters, four native sample rates, five supplied buffer lengths and two stimulus modes. With original Morph smoothing, zero cases exceeded 1 FS, maximum 0.471950352 FS. Removing smoothing under the same conditions caused six cases above 1 FS, maximum 2.21876264 FS. 18,022,400 mono samples and corresponding histories matched a separate reference recurrence with the same smoothed targets exactly. In 2,180 cases the PCM detects removing smoothing. Separate artificially forced rapid raw coefficient timelines yielded very large finite peaks; this is not evidence that the actual original application exhibits them.

Original internal-block selector, math helper, Morph smoother and DSP dispatch were executed in a private mapped PE research harness under Linux. Target construction and buffers were supplied by the harness. Not native Windows, not a fully initialized original voice or full application, not proof of overall stability. The original conditional gain feedback path and complete original control/update cadence still require qualification.

Private research archive: 125A-Z-Plane-X3-Original-Timeline-PRIVAT.zip SHA-256 42f085ce9fb5aa6718311184f4894f5bee6347c7a19f4dd7a9ad906c2c12bba2 (21 manifest entries verified). No original binaries, extracted coefficients, disassembly or original-derived source committed to this repository.

Decision: prioritize original dynamic architecture and preserve existing static references. Do not select P023 simply because its offline stability tests pass. Do not bypass the original control path with arbitrary raw DAW automation. Native Windows, actual original application, DAW, realtime, non-native rates and independent audit remain open. No release authorization.
