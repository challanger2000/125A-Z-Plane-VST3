# 125A Z-Plane VST3

## Development target

Independent C++/JUCE stereo VST3 audio effect for Windows x64, with a target of all 55 Emulator X3 filter types, original-reference fidelity, morph and resonance controls, a filter response display, LFO, envelope follower and morph step sequencer. No third-party reconstruction source is to be used. No release or working VST3 yet.

## Source and distribution boundary

The public repository and public CI must contain only material cleared for public use. Original executable modules, extracted coefficient banks/templates, private binary analysis, reference PCM and research harnesses stay outside Git and public CI. Use independent synthetic fixtures in public tests. A missing original resource must not be silently substituted. Distribution rights and JUCE license eligibility must be verified before release.

## Development and acceptance

Keep DSP independent of the host wrapper. Preserve measured arithmetic for normal signals; verify rate-dependent filter mapping, stability, stereo state isolation, automation/partition invariance, recall, failed asset loading and realtime callback deadlines. Compare against original routines and ultimately the original application. Use the 125A Test Lab and Steinberg Validator, plus actual Studio Pro acceptance. A scoped research pass is not a product pass.

## Development milestone P002 (2026-11-29)

The five previously open dynamic coefficient generators, including the Morph Designer, are reconstructed in the private C++ core. Direct comparisons with the pinned original module: 65,536 generator cases, 5,542,760 active coefficient words, zero mismatches; 259,588 PCM samples per scalar/SSE oracle, zero differences or nonfinite results. Release CTest 11/11, three detecting negative controls, and an instrumented local C++ UBSan check. All 55 filter types now have scoped original-reference core evidence, not complete product-level fidelity. P001 is preserved as historical evidence.

Still open: original user-facing control and special-filter semantics, dynamic transitions, full stability and realtime coverage, integration and native Windows/DAW validation, distribution clearance. No GitHub Actions triggered. Private P002 source/evidence remain outside public Git/CI.

## Development milestone P001 (2026-11-29)

The private host-independent C++ core has been implemented and compiled locally in Release mode. The original filter catalog and four native table sample rates have been identified. Scoped scalar/SIMD reference comparisons for the fixed-table paths, a detecting negative mutation, and stereo/transition safety checks have passed. The private core test suite reports 7/7. This is not a full product audit.

The five remaining dynamic coefficient generators and complete special-filter/control semantics remain open. No native Windows VST3 has been built or validated. JUCE is not installed in the current local research environment, and dependency retrieval was unavailable there. No GitHub Actions run was triggered. Original-derived implementation and evidence are retained in the private research workspace, not this public repository.

## Mandatory reading checkpoint (2026-11-29)

Engineering revision `eb2a10c130db7d3b5ab17d418a47716baa76789e` (challanger2000/125A-Engineering). All entries below were inspected in full from actual source; full means beginning to EOF, not a summary.

- START-HERE.md (`91a0e14dd24ff72874bbedf58962e0e8c14c444e`): full.
- README.md (`bd94e5a896bcc905af65ca5659e533eee854b46f`): full.
- ENGINEERING-GUARDRAILS.md (`31eaf7af587a7d22d7a384ecd8db6fe5b15b3f74`): lines 1–3212 inclusive (EOF, final empty line), consecutively inspected without omitted ranges.
- STANDARDS/: AI-ASSISTED-ENGINEERING (`12ce40b84b2acd79544dbd56ddb8c88cf342f4fd`), DSP-GUIDELINES (`0307c6c8d9b7158f9c1f9ffb467d83ee8d23a4ae`), PROFESSIONAL-PLUGIN-BEHAVIOR (`d9c696ee522faf84010f783f358b11c8c11dbdb5`), GUI-GUIDELINES (`556fdbf3568a77b8b2aebc2c7c14190e2ced31f1`), REPOSITORY-WORKFLOW (`e3553244e78a82f2ba1d4cc4936daca0e57d7bac`), SOURCE-BASELINE-GATE (`47a7ba32d333158b2bd84d7464e4c084a2bb40c4`), BRANDING (`0a8f3748494461087fcf2621dae45ca893386eb6`), DEMO-LICENSING (`6e523fb3a28dd90258842784683d6c31c1a14592`), PROMOTIONAL-RENDERS (`3443368717e35d1c3fc60c24ff4558556e617493`), V3-DEVELOPMENT (`7a7b1300301c416bc53b2ed51c0f4cd40877310d`): full.
- QA/: AUDIT-COMPLETENESS-CONTRACT (`1bb7508e1fd482503d0c1198f2a8e38f40e0a88f`), RELEASE-QA (`fb11d2a3057817b14234d13563edc200b5e7b147`), REALTIME-QA (`9a157249bd1e6a561bf8a527554ea2fdbe6f8a8a`), AUDIO-FIXTURES (`367c478d8c96970fc23d5d58ab712830ed537687`): full.
- RESEARCH/: SOURCES, OPEN-QUESTIONS, REJECTED-APPROACHES, RESAMPLING-OVERSAMPLING, PSYCHOACOUSTICS-PERCEPTION, DIFFERENTIABLE-DSP, EXTERNAL-PROJECTS/INDEX and notes pluginval, freefx, Prism, DSPark, r8brain, Oversimple, TONE3000-Plugin, nilamp, GestureSynth, ADAC, Glint, LSP-DSP-Units and x42-meters: full at the immutable Engineering revision above.
- ROADMAP/: DEMO-ROLLOUT and V3-CANDIDATES: full at that revision.
- Branding: challanger2000/125A-Branding revision `20c4d9d2a3b37e6a8d17e693ed76d9351203c288`, README (`22fb9f988d0f53ec984981722f9a2a5acaa00d7c`): full. Master logo source identified; no artwork integration performed.

Applicable reading gate COMPLETE for the current new-filter project scope. Unrelated product-specific amp, tape, reverb, spatial and synthesis research is not part of this assignment. Recheck revisions and read newly relevant sources before extending scope. No production implementation, build, CI or QA result is claimed.

Apply the architecture and framework rules in START-HERE, DSP and host standards, sample-accurate automation and state consistency, transactional resource loading, nonfinite recovery, independent original-reference tests, meaningful negative controls, realtime deadlines, complete host lifecycle and release gates. Preserve private original-reference assets outside public Git and CI. The reading receipt is not a QA PASS.
