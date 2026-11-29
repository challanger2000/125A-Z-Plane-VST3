# P003 host integration (development only)

The JUCE host adapter is separated from the private reconstruction by a narrow versioned C ABI. Public CI builds only the host adapter. It does not contain, download or test the original module, derived filter data, private DSP code or genuine PCM. The host explicitly indicates missing or rejected backend; a missing backend is not functional audio acceptance.

The provisional generic editor has all control parameters and a static response display. It is not approved product artwork. The product-level control laws, state, sample-rate coverage, VST3 validation, private native PCM, modulation/automation, tail and real-time checks remain open. No release approval. JUCE 8.0.12 pinned to 29396c22c93392d6738e021b83196283d6e4d850; license eligibility for distribution remains to be verified. No license grant or proprietary asset publication is made by this commit.
