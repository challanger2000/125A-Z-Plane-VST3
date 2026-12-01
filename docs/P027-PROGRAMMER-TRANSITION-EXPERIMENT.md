# P027 private programmer transition experiment — NOT RELEASE READY

P026 remains the retained baseline; no product host/source changes or public CI build. Host 40bef043f701d052810d3dff454b31724e724d40. Engineering 3e5232bf7b52dbc845c52f6038742f4ea3249249; current START-HERE and new guardrail inspected. Complete independent audit reading/coverage not established.

Owner prioritizes practical relevance and original DSP. The experimental adapter extends the existing 15 ms dual-core topology transition to changes of active programmer fields (18–21 dynamic controls, 22 enabled Designer sections). Original coefficient generation, recurrence, gain, Morph smoothing and regular Morph/Resonance scheduling unchanged. No limiter or new rate threshold. Original application control cadence not established. Programmer transitions are intentionally a different host-adapter behavior; prior dynamic original references involving changed programmer fields must be retained, not silently rebaselined.

Executed local source and/or exact mapped Windows PE (Linux):
- P026-01 exact periodic screen 9000 cases per source/PE, 9 rates, no excursions above 1 or process failures, worst .0104073919356 FS; retained negative 16 hits, worst 62425172 FS. 48k four-second 256-frame dwell case prior 1.88474212014e35, experiment .00231776409782 FS.
- Additional 9000 periodic Morph/Resonance-only cases with fixed programmer fields, mapped PE, no excursions above 1 or process failures, max .144766911864 FS.
- 504 single programmer edit cases, nine rates, 28 fields, both directions, separately driven A and B cores and explicit 15 ms mix oracle: 3,170,608 sample values exact, all detect omitting edit.
- 336 practical full-range sweeps, four native rates, 28 fields, .2/1/2-second ramps, continuous low multitone, .2-second settling: all detect edit, zero errors/overs, max .0127981258556 FS, maximum adjacent left delta .00117262214189, final 10 ms max difference vs continuously driven endpoint 1.15483999252e-7 FS.
- Static 672 frozen cases exact; 896 original dispatcher modulation cases exact (42,571,200 values); 288 fixed Designer gain cases exact (extreme original-unit diagnostic still exceeds 1, not musical-level qualification); short events 128/128 detect; combined 54 cases exact partition and stereo; source 1485 stress and 224 lifecycle; mapped PE 216 latent activation, 468 active controls, 864 repeated inactive controls. Scoped test results only.

Private exact candidate DLL SHA256 20312ebe5fd4b8fd80b2a8431f71a937049dfe5bd92dc6d2ec40f3271de3fece. Private 125A-Z-Plane-P027-Programmer-Versuch-PRIVAT.zip SHA256 4be1364303db0db2990a8dc53d1ccb561263d2851c3551d00ca8349695891c13; 91 manifest entries and CRC verified. Source, diff, tests, logs retained privately; original reference bytes/module remain in previous checkpoint. No private assets uploaded.

P027 native Windows host/GUI, realtime cost during rapid programmer edits, listening and full original application control policy, complete host audit and independent review remain open. No full audit, release or audition approval; no new native test requested at this point. Do not treat finite stress samples as global stability proof.
