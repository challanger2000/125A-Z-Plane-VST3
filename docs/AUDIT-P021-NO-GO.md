# P021 adversarial self-audit — NO-GO / PARTIAL

Product 40bef043f701d052810d3dff454b31724e724d40, Windows x64 VST3, exact private R1 engine unchanged. Engineering baseline b71b1b8f27ecd261dd9f51f1136ed549617244bf. START-HERE and AUDIT-COMPLETENESS-CONTRACT reread; applicable prior same-assignment reading retained, RELEASE-QA, REALTIME-QA, AUDIO-FIXTURES and PROFESSIONAL-PLUGIN-BEHAVIOR revisited. Codex unavailable; this is a self-challenge, not independent review.

## Findings

- **P021-01 HIGH — inactive Morph Designer section edits perturb active modulation.** Disabled section frequency/resonance fields invalidate active target scheduling despite having no current acoustic contribution. Exact mapped private Windows PE under Linux: 648/648 modulated comparisons differ versus omitted edits, 216/216 static controls exact, 864/864 active detecting controls. Largest relative difference energy -12.06 dB (not output level change), maximum absolute sample error 0.0139081 FS. Single-edit tests also detect the issue. Test-only active-section comparison correction: 864/864 neutral/static comparisons exact, 864/864 active controls detect. Existing modulation suite holds programmer fields constant; dense tests vary morph/resonance only; synthetic routing does not prove DSP invariance. Production unchanged. Native exported VST3 counterprobe and actual correction regression NOT RUN.
- **P021-02 MEDIUM — private report acceptance weakness.** Presence-only regex checks accept contradictory appended result lines or overlook JSON inconsistency in isolated equivalent checks. Actual Windows PowerShell mutation NOT RUN. Retained actual P021 reports independently checked consistent. Use unique matched structured/text reports and fail-closed negatives.
- **Existing timing gate:** 43/126720 unpaced callback wall-duration excursions, max normalized 1.7916. Cannot establish causation or actual ASIO behavior; no unconditional realtime PASS.

## Scoped evidence

87/87 outer, 130/130 nested checkpoint and 87/87 returned hashes verified. Original routine tests 11/11, frozen static 672/672 exact; 1,448,856 valid preparation calls without failure (not full rendering evidence); 224 reset/partition/recovery cases, 480 DFT comparisons; R1 topology and inactive modulation corrections reconfirmed; 1008 lifecycle comparisons per local source and mapped PE with detecting controls. Retained actual Windows P021 lifecycle 90/90, P020 negative 90/90; static, modulation and stress references passed in prior native runs, Validator 47/47 and Tester 46/0/0. Those existing tests do not negate P021-01.

## Closing boundary

Source inventory, production paths, test assertions, GUI and 54-ID matrix documented in private report. Historical workflows and full external dependency/research harness review incomplete; full per-control native audio/GUI/recall, native topology-specific queue, actual Studio Pro/ASIO, original dynamic semantics, programme audio/listening and distribution clearance unverified. No FULL AUDIT, independent audit, or release approval. No product changes or build. Private evidence package SHA256 c86770edcd0a9afd9b532a0b1e0a60f37be2283489c2f7b3a6b24609ad06c028; private source, actual binaries and references remain outside public Git.
