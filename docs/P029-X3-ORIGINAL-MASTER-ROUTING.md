# P029 — original X3 headroom and master routing
2026-12-01. Engineering tree unchanged d7269c66337e9eab29ab2c0521df0c758340e874. Research only; no shipping code or binary changed. Original private x64 PE SHA256 32b08c9bbe19c97cdbf11493576fc09231b1ebb9770d85330f5fa9948db7bf07. Ghidra not available in current environment; static disassembly/xrefs and direct execution of isolated original MS ABI routines on Linux. No complete application run.

## Recovered preference and routing
- Headroom preference load xref RVA 0x17f44, default integer 7 at 0x17f6e. Engine init at 0x1e600b–0x1e603d negates stored integer, uses binary64 exponent .05 times dB and original pow routine 0x5138a0, stores float linear gain at engine+0x30. Preference save uses -20*log10 at 0x16afa–0x16b5c. Original pow executed at -7 dB, gain .446683586 (bits 3ee4b3b6). Resolves English/German manual discrepancy for this binary's default, not actual user preference.
- Master level property 681 setter 0x2a4f90: binary32 exponent db*.05f, original binary64 pow(10,exponent), rounds float, stores engine+0x7c and updates target parameter. 109 integer dB test positions -96..+12, zero bit mismatches against independent arithmetic; not evidence of original UI range.
- Part render at 0x2ad6a0 / 0x2ac470: voice sum then product of part parameter gains and original global headroom (engine+0x30), gain ramp on part buffer then weighted accumulation into bus. See 0x2ade8d–0x2adf97 and 0x2ad4c3–0x2ad5be. Main engine 0x2abe00 clears buses, processes parts, optional main effects, then main limiter at 0x2ac060–0x2ac085. Auxiliary effect and gain ramp precede limiter call at 0x2ac214; exact aux state aliasing and full routing not established. Do not equate unity test part weights with all presets or synth voice gain.
- CPhantomBuffer scalar ramp 0x2b5970 and CPhantomSSEBuffer ramp 0x2e2c60 executed against independent arithmetic across 576 stereo cases, 130816 float values each, zero bit differences. 360 cases distinguish SSE even/odd gain increment ordering from scalar ramp. SSE in-place constant scaling 0x2e2b80 / 0x2e2a70 verified in integrated isolated tests below. Scalar in-place special path not qualified.

## Original bus-routine replay
Actual private P029 raw static and switch matrices as prior limiter report (224 cases each, four native rates, 250 ms, -18 dBFS input, 56 choices). Apply original -7 dB constant scaling and unity bus accumulation using original SSE routines on 128-frame blocks, then actual original interleaved limiter, with no additional gain or FX. Four limiter states each. Independent float reference checks every output scalar and final limiter state. Initial reference mismatch corrected by enforcing float abs overload rather than unqualified fabs; full rerun passed, not counted as initial pass.

| stimulus | limiter setting | overs >1 FS /224 | frames >1 FS | peak FS |
|---|---:|---:|---:|---:|
| static | off |49|692075|53.9469299|
| static |30|20|5188|8.50517559|
| static |50|15|2062|5.8475914|
| static |100|2|10|1.32075226|
| switch |off|49|559539|53.9469032|
| switch |30|11|2674|3.17990398|
| switch |50|6|504|1.72069871|
| switch |100|0|0|.660857558|

1792 isolated cases, 85142400 scalar values bit-identical. Silent right and finite outputs checked. Raw stimulus hashes static a5fa854acb54dd426fd2689c287353f7776aebd9147b717f617c2fd1d63ab58e, switch d9334404463d8a385ce6853bf953fe844a29411fe6c523a18223dcac0358214a. Local probe source hash c8e377540d781f84ab891933c583e6fd2e102d00a4477145772daa4ac0c3bdbd, log 0e859bc866c8a6e2889fddd4b3d541d616867a746f34ec27a34ffe33927ab891. Private test artifacts not committed.
## Limits / release status
This establishes real original master routines and the default headroom, not bit-exact end-to-end live X3 application behavior. Actual part/envelope levels, exact live filter-change path and limiter preference state remain to be verified. Test switch stimulus uses existing P029 transition; it is NOT proof of original transition timing. At limiter setting 100, two static cases still exceed FS even with original default headroom. No blanket hearing safety claim; no arbitrary compensation/brickwall changes. Previous native QA-only workflow failure remains unresolved. P029 not released.
