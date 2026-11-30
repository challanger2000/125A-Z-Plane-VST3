# P016 native private Windows result — 2026-11-30

**NO-GO / PARTIAL.** Exact production host 5da2e7914641df1b2b647cf3ba20694955e44d60, host module SHA256 3c3a78e9eeb5d85c980218d2aa5430945d50cc877b7c91095f82f1349d188841, DSP SHA256 a156b70a39fdf168aaa60251765518a64e1abc36cbb2d7bc576a604bad8fe31f. Owner RESULT-20261130-152249-587(1).zip SHA256 fdfec5b747a66945515bf52be8fbadaaaa0532b5e9ea540315865da1f911f907. Archive CRCs and all 12 reported hashes independently matched against private test package. Windows NT 10.0.26300.0 x64. No private binaries, reference data or owner report uploaded to public CI.

## Native functional scope PASS
- Frozen original-rate reference: 672 cases plus 4 dry cases; 5,537,792 compared stereo values, exact zero error; dry negative control detects all 55 active filters.
- Modulation: 896 cases, 85,310,400 compared stereo values including 168,000 P016 checkpoints, zero error; 500,640 unpaced callbacks, zero excursions, max 176.9 us. Checkpoints derived from corrected engine, NOT independent proof of dynamic original fidelity.
- Stress: 990 low-input cases all six rates, zero failures, peak .292852 FS; 192 pulse cases min difference 8.55305e-6; warm bypass exact dry and silent reenable peak 8.70541e-20.
- Dense native VST3 automation: 330 cases, 84,480 callbacks, 10,813,440 stereo values, max difference 1.17546e-38, peak .0187508. Direct-engine comparison verifies actual host transport; not an independent X3 oracle.
- Editor five lifecycle cycles and I/O probe passed; individual gestures and concurrent controller/edit/recall qualification remain open.

## Remaining failures
1. Dense timing: unpaced wall ratios p95=.269837, p99=.5271, max=1.6362, 166 excursions. No real ASIO result. Prior local thread CPU excursions mean scheduler alone cannot be assumed responsible. Need per-rate/filter timing and independently checked bounded workload optimization. Preserve exact frozen PCM and detecting short-pulse regression. Do not waive failed timing gate.
2. Actual pinned tester v0.2.10: 45 PASS/0 WARNING/1 FAIL. Validator 46/47, single precision Process Format: IComponent::setActive(true) failed immediately after Tested Sample Rates header. Other tests passed. Public synthetic CI 47/47 is not product evidence. Actual private targetAtRate accepts only 44.1/48/88.2/96/176.4/192 kHz, whereas JUCE setupProcessing accepts rates before private activation. Current upstream Steinberg ProcessFormatTest begins at 22050 Hz and also tests 32000,384000 and unusual rates; likely first rejected rate 22050, not directly logged in owner result. Confirm exact pinned validator and distinguish rejected setup from accepted setup/failed activation. Correct truthful support/activation contract, not silent dry fallback or weakened QA.

Remaining independent audit, actual original application dynamic/special behavior, GUI gestures, real audio/listening and Studio Pro/ASIO not verified. Product unchanged. Documentation-only checkpoint, no build.
