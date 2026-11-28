# GL/GLES full-target isolated Layer (P4b candidate)

Follow #412 and #414. This slice implements `Context::begin_layer(opacity)`
and `end_layer()` in the existing GL/GLES command stream. Vulkan explicitly
rejects both operations. No FlexUI capability is published yet.

* The parent is drawn in order; a group starts on an independently cleared
  RGBA8 + D24S8 scratch owned by the same Context. Child commands retain the
  normal straight-RGBA primitive/Material fragment ABI.
* Source alpha uses source-over and stores associated RGB. A fixed native
  composite samples the same physical texel, multiplies all four channels
  by group opacity exactly once and uses ONE / ONE_MINUS_SRC_ALPHA for RGB.
  The parent's declared alpha mode is retained (legacy additive or capture
  source-over). The scratch is private, not a CPU-backed Image.
* Parent scissor or convex stencil is restored for composition and later
  siblings. Source clip is independent. Layer frames have a full-target
  clear boundary. Host still owns any external GL state restoration.
* One full-extent scratch, non-nested scopes only, one sample; fixed physical
  size after first allocation. Other sizes can still use ordinary drawing,
  but another layer requires Context recreation. No hidden fallback.
* Pixel and per-frame layer/work-pixel limits are explicit. The scratch's
  nominal color/stencil payload is eight bytes per pixel; driver storage,
  aggregate multi-Context memory and loss/recovery are not yet qualified.
  Allocation and program realization precede parent clear. Allocation
  failure restores bindings, destroys the candidate and leaves commands.
* Sequential reuse follows single GL context ordering: switch to parent
  before sampling, then clear scratch for the next group. No per-pass wait,
  texture feedback, or CPU pixel transfer in the production path.

The existing real desktop GL and native GLES pixel tests exercise solid +
image/Material children with overlap at 0.5 group opacity, a translucent
parent, parent/source scissor and convex stencil, following siblings,
sequential and empty groups, invalid/unbalanced/nested scopes and zero
opacity. Only final test readback is used. Vulkan tests require explicit
unsupported rejection. Require exact source HEAD CI before integration.

Remaining: resize/reallocation retirement, nested/bounded subextent layers,
Vulkan pipeline/target variants and leases, actual FlexUI RenderPlan binding
and transactional resource admission, multipass filters, backdrop, damage,
loss/recovery and measured resource/time evidence. No claim of completed M0.
