# Native raster image tint bridge (P3b)

Tracks #100, #97 and #414. The existing ImageWidget samples registered native
strength and RGBA properties from the owning Box's transition/animation managers
(or native base style when unmounted). DrawImageCommand snapshots the resolved
multiplier; signatures include it. Exact identity uses ordinary drawing.
Explicit EffectId selection and prepublication resource admission remain pending.

The immediate raster profile rejects nonidentity SVG, unsupported/retained
backends and simultaneous sampled shadow or blur. CPU command preflight occurs
before frame replay. Native asset preparation and full UI transaction rollback
are not implemented here. The gCanvas adapter reuses its image cache and one
Context-owned color-matrix Material per adapter. It writes the generated CMeta
matrix, with global opacity composed into alpha exactly once; existing draw
enqueue semantics snapshot parameters. No new shader, compiler or GPU ABI.

Extend existing command tests for ImageWidget emission and rejected replay;
extend existing Flex-on-gCanvas GPU tests with two different tints, opacity,
clip, normal draw interleave and stable resource/program/pipeline counts.
Reuse existing GUI CI for actual execution. This is not a claim of qualified
pixels until CI executes. Native Tailwind authoring via #334–#339, real Toad
mutations, scoped admission, actual app animation, GLES/Android FlexUI and
other device qualification remain subsequent work. #85/#412 stay open.
