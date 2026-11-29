# 125A Z-Plane VST3

## Development target

Independent C++/JUCE stereo VST3 audio effect for Windows x64, with a target of all 55 Emulator X3 filter types, original-reference fidelity, morph and resonance controls, a filter response display, LFO, envelope follower and morph step sequencer. No third-party reconstruction source is to be used. No release or working VST3 yet.

## Source and distribution boundary

The public repository and public CI must contain only material cleared for public use. Original executable modules, extracted coefficient banks/templates, private binary analysis, reference PCM and research harnesses stay outside Git and public CI. Use independent synthetic fixtures in public tests. A missing original resource must not be silently substituted. Distribution rights and JUCE license eligibility must be verified before release.

## Development and acceptance

Keep DSP independent of the host wrapper. Preserve measured arithmetic for normal signals; verify rate-dependent filter mapping, stability, stereo state isolation, automation/partition invariance, recall, failed asset loading and realtime callback deadlines. Compare against original routines and ultimately the original application. Use the 125A Test Lab and Steinberg Validator, plus actual Studio Pro acceptance. A scoped research pass is not a product pass.

## Mandatory reading checkpoint (2026-11-29)

Engineering revision `eb2a10c130db7d3b5ab17d418a47716baa76789e`.

- START-HERE.md (`91a0e14dd24ff72874bbedf58962e0e8c14c444e`): complete.
- README.md (`bd94e5a896bcc905af65ca5659e533eee854b46f`): complete.
- ENGINEERING-GUARDRAILS.md (`31eaf7af587a7d22d7a384ecd8db6fe5b15b3f74`): inspected lines 1–200; resume at 201 to EOF. Remaining extent not yet verified.
- Relevant STANDARDS, QA, RESEARCH, ROADMAP and Branding: not yet inspected for this assignment.

Gate INCOMPLETE: no production implementation or build started. Initial repository bootstrap only. Apply exact sample-boundary transition scheduling, coherent save snapshots, float32 overflow recovery, proper audio-input host fixtures and transactional resource reload. No CI configured or triggered.
