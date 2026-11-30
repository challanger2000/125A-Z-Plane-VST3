# P013 verified evidence and private integration candidate — 2026-11-30

**Status: PARTIAL / NOT RELEASE APPROVED.** No new host build triggered by this documentation checkpoint.

## Native Windows host (public synthetic DSP only)

Exact build: 3817d91683c30573bbd6ce39e4537ac723f0abab; Actions run [46335706630](https://github.com/challanger2000/125A-Z-Plane-VST3/actions/runs/46335706630), artifact 15339474747, ZIP SHA-256 5ed375deb94d9795567cefb32a8bf3d4957d10ea3e2aaee1fa155e4c448be6f0. Downloaded archive identity and CRC verified. Host module SHA-256 538354e0509463094d42f84ad97b0f851266abd8696749a043aa7b210593d032.

- Steinberg validator 47/47; 125A Tester 46 PASS / 0 WARNING / 0 FAIL.
- Two runs of 1000 quiet and 6000 dense callbacks: zero blocking critical-section acquisitions; one nonblocking try per callback. Real lock contention: returned while another thread owned the lock, exact silence, normal audio after release. P012 negative control waited. No claim that normal audio continues during invalid concurrent lifecycle ownership.
- Concurrent save: zero torn states among 6110 and 6156 saves in two runs; old baseline 1107/2451 torn.
- Exact synthetic step and ramp automation, nine partitions, eight malformed state classes, short stream, stale queue/recall, editor lifecycle and fresh-instance state passed within the reported fixtures.
- All these native results use synthetic DSP. They must not be assigned to the private filter product.

## Private local recovery and DSP evidence

Transient P005–P009 source/build directories were absent from the current environment. Recovered from preserved P004/P002 source archives and exact supplied installer; reapplied the mixed-response correction, not a byte-identical claim against the lost P005 DLL. Original identity verified, all original CTests 11/11. 480 actual ABI impulse/response points passed; old wet-only display negative control failed at mix=0. 224 reset/partition/fault recovery cases, 4587520 stereo values per path; 200000 dynamic target tests and 18144 fixed-grid cases without detected unstable poles/nonfinite outputs; 89600 unpaced local callbacks without measured deadline overrun or processing fault in this execution. Separately executed mapped Windows PE: 224 cases, 1365504 stereo values, 1120 response points, no differences/errors. Linux with CRT stand-ins, NOT native Windows. No private code or assets uploaded to GitHub.

Assembled local private test candidate using exact P013 host plus actual restored DSP, verified ZIP integrity and each member's SHA-256. Separate private reproducibility archive saved with scripts, excluding generated proprietary assets. No public binary release.

## Remaining acceptance boundaries

- Native full-product Windows execution / tester / validator using the actual private module: NOT RUN; no available authorized private Windows runtime. Public CI cannot carry original-derived data or binaries.
- Actual Studio Pro / physical ASIO, full editor automation tracking and simultaneous UI edits: NOT RUN.
- Four original native rates 44.1/48/96/192 kHz supported by private engine; unsupported rates including 88.2/176.4 currently pass dry signal and expose initialization error. Synthetic fixture support is not proof of actual private support.
- Original Zoom Peaks special metadata, full original parameter/voice-control mapping and original application-level fidelity: NOT VERIFIED. DSP comparisons certify exercised routines, not complete instrument behavior.
- Static target display does not represent live modulated response.
- JUCE commercial/open-source eligibility and redistribution rights for original-derived material: not cleared for release.
- FULL AUDIT cannot be claimed. Avoid repeating synthetic Windows builds as a substitute for missing native private evidence.

Engineering source checked at f96b5e8e414229eb47bab0bb51fa46e9e61ea8ff, current START-HERE inspected. Previous completed reading coverage and reviewed appended guardrail retained.
