#include "hdr_surface.h"
#include "../video/hdr_color.h"
#include "../video/raw_color.h"
#import <Metal/Metal.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace gUIkits::mobile::ios {
namespace {
constexpr char preamble[] = R"msl(
#include <metal_stdlib>
using namespace metal;
using vec3 = float3;
using vec4 = float4;
using mat3 = float3x3;
#define chooseColor select
#define greaterThan(a,b) ((a) > (b))
)msl";

constexpr char shader[] = R"msl(
struct Varyings { float4 position [[position]]; float2 uv; };
struct Params {
  uint w, h, turn, mirror, pq, edr;
  float headroom;
  uint raw;
  float gains[3], matrix[9], edits[4];
};

vertex Varyings hdrVertex(uint id [[vertex_id]]) {
  float2 p = float2((id << 1) & 2, id & 2);
  return {float4(p * 2.0 - 1.0, 0.0, 1.0), float2(p.x, 1.0 - p.y)};
}

fragment float4 hdrFragment(Varyings in [[stage_in]],
    device const ushort *samples [[buffer(0)]], constant Params &params [[buffer(1)]]) {
  float2 p = in.uv;
  if (params.mirror) p.x = 1.0 - p.x;
  if (params.turn == 1) p = float2(p.y, 1.0 - p.x);
  else if (params.turn == 2) p = 1.0 - p;
  else if (params.turn == 3) p = float2(1.0 - p.y, p.x);
  uint2 size = uint2(params.w, params.h);
  uint2 xy = min(uint2(saturate(p) * float2(size)), size - 1u);
  uint index = xy.y * params.w + xy.x;
  float3 value;
  if (params.raw) {
    uint base = 3u * index;
    float3 sensor = float3(samples[base], samples[base+1], samples[base+2]) / 65535.0;
    float3 gains(params.gains[0], params.gains[1], params.gains[2]);
    float3x3 camera(float3(params.matrix[0], params.matrix[1], params.matrix[2]),
                    float3(params.matrix[3], params.matrix[4], params.matrix[5]),
                    float3(params.matrix[6], params.matrix[7], params.matrix[8]));
    float4 edits(params.edits[0], params.edits[1], params.edits[2], params.edits[3]);
    float3 rgb = rawLinear(sensor, gains, camera, edits);
    if (!params.edr) return float4(rawSdr(rgb), 1.0);
    value = rawWide(rgb);
  } else {
    uint uv = params.w * params.h + (xy.y / 2) * params.w + (xy.x & ~1u);
    float3 rgb = bt2020(float(samples[index] >> 6), float(samples[uv] >> 6),
                        float(samples[uv + 1] >> 6));
    float3 nits = toNits(rgb, params.pq != 0);
    if (!params.edr) return float4(sdr(nits), 1.0);
    value = nits / 203.0;
  }
  // Extended linear BT.2020. Bound highlights to current EDR headroom.
  float peak = max(value.r, max(value.g, value.b));
  if (peak > 0.75) {
    float range = params.headroom - 0.75;
    float excess = peak - 0.75;
    value *= (0.75 + range * excess / (range + excess)) / peak;
  }
  return float4(value, 1.0);
}
)msl";

struct Params {
  uint32_t w, h, turn, mirror, pq, edr;
  float headroom;
  uint32_t raw;
  float gains[3], matrix[9], edits[4];
};
static_assert(sizeof(Params) == 96);
} // namespace

struct MetalHdrSurface::Impl {
  CAMetalLayer *layer = nil;
  id<MTLCommandQueue> queue = nil;
  id<MTLRenderPipelineState> pipeline = nil;
  bool edr = false;
  struct Slot {
    id<MTLBuffer> buffer = nil;
    dispatch_semaphore_t free = dispatch_semaphore_create(1);
  } slots[3];
  unsigned index = 0;
  id<MTLBuffer> linear = nil;
  Params photo{};
};

MetalHdrSurface::MetalHdrSurface() : impl_(std::make_unique<Impl>()) {}
MetalHdrSurface::~MetalHdrSurface() = default;
bool MetalHdrSurface::edr_enabled() const { return impl_->edr; }

std::unique_ptr<MetalHdrSurface> MetalHdrSurface::create(CAMetalLayer *layer, bool allow_edr) {
  if (!layer || ![NSThread isMainThread]) return {};
  auto result = std::unique_ptr<MetalHdrSurface>(new MetalHdrSurface());
  auto &p = *result->impl_;
  id<MTLDevice> device = layer.device ?: MTLCreateSystemDefaultDevice();
  if (!device) return {};
  if (@available(iOS 16.0, *)) p.edr = allow_edr;
  const auto format = p.edr ? MTLPixelFormatRGBA16Float : MTLPixelFormatBGRA8Unorm;
  const std::string source = std::string(preamble) + detail::hdr_color + detail::raw_color + shader;
  NSError *error = nil;
  id<MTLLibrary> lib = [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()]
                                           options:nil error:&error];
  if (!lib) { NSLog(@"HDR shader error %@", error); return {}; }
  MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
  desc.vertexFunction = [lib newFunctionWithName:@"hdrVertex"];
  desc.fragmentFunction = [lib newFunctionWithName:@"hdrFragment"];
  desc.colorAttachments[0].pixelFormat = format;
  p.pipeline = [device newRenderPipelineStateWithDescriptor:desc error:&error];
  p.queue = [device newCommandQueue];
  if (!p.pipeline || !p.queue) return {};
  CGColorSpaceRef space = CGColorSpaceCreateWithName(
      p.edr ? kCGColorSpaceExtendedLinearITUR_2020 : kCGColorSpaceSRGB);
  if (!space) return {};
  layer.device = device;
  layer.pixelFormat = format;
  layer.colorspace = space;
  CGColorSpaceRelease(space);
  if (@available(iOS 16.0, *)) layer.wantsExtendedDynamicRangeContent = p.edr;
  p.layer = layer;
  return result;
}

bool MetalHdrSurface::upload_raw(const RawPreview &source) {
  clear_raw();
  if (!source.valid()) return false;
  auto &p = *impl_;
  const auto bytes = static_cast<std::size_t>(source.width) * source.height * 6;
  p.linear = [p.queue.device newBufferWithBytes:source.rgb length:bytes
                                       options:MTLResourceStorageModeShared];
  if (!p.linear) return false;
  p.photo.raw = 1;
  p.photo.w = source.width;
  p.photo.h = source.height;
  std::copy_n(source.gains, 3, p.photo.gains);
  std::copy_n(source.matrix, 9, p.photo.matrix);
  return true;
}

void MetalHdrSurface::clear_raw() {
  impl_->linear = nil;
  impl_->photo = {};
}

bool MetalHdrSurface::present_raw(const RawAdjustments &edits, float headroom, int angle, bool mirror) {
  if (!impl_->linear || !edits.valid()) return false;
  return submit(nullptr, edits, headroom, angle, mirror);
}

bool MetalHdrSurface::present(const CameraOutput &frame, float headroom, int angle, bool mirror) {
  if (!frame.is_hdr_video()) return false;
  return submit(&frame, {}, headroom, angle, mirror);
}

bool MetalHdrSurface::submit(const CameraOutput *frame, const RawAdjustments &edits,
                             float headroom, int angle, bool mirror) {
  auto &p = *impl_;
  if (angle % 90 || !std::isfinite(headroom)) return false;
  @autoreleasepool {
    auto &slot = p.slots[p.index];
    dispatch_semaphore_t ready = slot.free;
    if (dispatch_semaphore_wait(ready, DISPATCH_TIME_NOW)) return false;
    id<MTLBuffer> input = p.linear;
    Params params = p.photo;
    if (frame) {
      const auto bytes = frame->packed_size();
      if (!bytes) { dispatch_semaphore_signal(ready); return false; }
      if (slot.buffer.length < bytes)
        slot.buffer = [p.queue.device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
      if (!slot.buffer || !frame->copy_to(static_cast<uint8_t *>(slot.buffer.contents), bytes)) {
        dispatch_semaphore_signal(ready);
        return false;
      }
      input = slot.buffer;
      params = {};
      params.w = frame->width;
      params.h = frame->height;
      params.pq = frame->encoding == CameraEncoding::P010Pq;
    } else {
      params.edits[0] = edits.ev;
      params.edits[1] = edits.warmth;
      params.edits[2] = edits.highlights;
      params.edits[3] = edits.shadows;
    }
    id<CAMetalDrawable> drawable = [p.layer nextDrawable];
    id<MTLCommandBuffer> command = [p.queue commandBuffer];
    if (!drawable || !command) { dispatch_semaphore_signal(ready); return false; }
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = drawable.texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    id<MTLRenderCommandEncoder> encoder = [command renderCommandEncoderWithDescriptor:pass];
    if (!encoder) { dispatch_semaphore_signal(ready); return false; }
    const auto turn = uint32_t((angle / 90 % 4 + 4) % 4);
    params.turn = turn;
    params.mirror = mirror;
    params.edr = p.edr;
    params.headroom = std::clamp(headroom, 1.f, 50.f);
    double w = turn & 1 ? params.h : params.w, h = turn & 1 ? params.w : params.h;
    const double dw = drawable.texture.width, dh = drawable.texture.height;
    const double scale = std::min(dw / w, dh / h);
    w *= scale;
    h *= scale;
    const MTLViewport viewport{(dw - w)/2, (dh - h)/2, w, h, 0, 1};
    [encoder setViewport:viewport];
    [encoder setRenderPipelineState:p.pipeline];
    [encoder setFragmentBuffer:input offset:0 atIndex:0];
    [encoder setFragmentBytes:&params length:sizeof params atIndex:1];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
    [command addCompletedHandler:^(id<MTLCommandBuffer>) { dispatch_semaphore_signal(ready); }];
    [command presentDrawable:drawable];
    [command commit];
    p.index = (p.index + 1) % 3;
    return true;
  }
}
} // namespace gUIkits::mobile::ios
