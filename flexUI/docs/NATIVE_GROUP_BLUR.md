# P4h.3a — native typed logical subtree blur

Advances #412/#414/#17 on #444. GroupBlur (ID 29) is a non-inherited
logical radius in [0,8], default zero. Native Tailwind accepts
group-blur-0 through group-blur-8 and bracket numeric values such as
group-blur-[2.5] (logical pixels, not CSS units). Existing Binding and Toad
numeric mutation use the same range, checked before narrowing. Zero is
identity. Mounted XML may declare hover/unconditional rules, including
off baselines requiring the backend capability. One element may not
declare both fixed and variable blur; a live conflicting pair rejects
command recording. Distinct sibling/nested layers may mix both ABIs.
Ordinary opacity and primitive blur are unchanged.

The render manager snapshots logical radius, including existing typed
transition/animation sample paths, in BeginLayerCommand. No new CSS
keyframe parser or easing grammar. gCanvas converts using actual surface
scale: owned frame pixel_ratio; borrowed Context metrics scale_x * dpi_scale,
requiring isotropic scale. Physical radius = ceil(logical * scale),
sigma = max(0.25, logical * scale / 2). Reject physical values outside
(0,8] before replay, with no max-radius clamp or automatic downsampling.
Effect is applied to captured post-transform surface pixels.

Full-frame preflight counts each layer plus two extra work units per
fixed filter and 36 extra per variable filter (37 total), retained depth,
shared scratch and frame slots. Check maximum logical blur against proposed
metrics before begin_frame, then use embedded Gaussian17. Unsupported
and retained targets reject. Existing full-target, culling, overlay and
resource-transaction boundaries remain; local extents/halo/backdrop/damage
are not delivered here.

Existing compiler, registry, XML/Binding, Toad interpreter/JIT,
RenderCommand replay/signature and actual Flex/gCanvas GL/Vulkan fixture
tests extend to this contract (2x borrowed DPI impulse and above-bound
rejection). No new workflow/executable. No local full native or GPU success
claimed; real editor and wider DPI/animation acceptance remain next.
