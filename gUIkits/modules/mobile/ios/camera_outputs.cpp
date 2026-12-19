#include "camera_outputs.h"
#include <climits>
#include <algorithm>

namespace gUIkits::mobile::ios {
namespace {
bool deliver(CameraOutput frame, CMTime time, CameraSink sink, void *user) {
  if (!sink || !frame.packed_size() || !CMTIME_IS_NUMERIC(time)) return false;
  const auto us = CMTimeConvertScale(time, 1000000, kCMTimeRoundingMethod_Default);
  if (!CMTIME_IS_NUMERIC(us) || us.value < 0) return false;
  frame.timestamp_us = static_cast<std::uint64_t>(us.value);
  sink(frame, user);
  return true;
}

struct ReadLock {
  CVPixelBufferRef buffer;
  ~ReadLock() { CVPixelBufferUnlockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly); }
};
} // namespace

AVCapturePhotoSettings *jpeg_settings(AVCapturePhotoOutput *output) {
  if (![output.availablePhotoCodecTypes containsObject:AVVideoCodecTypeJPEG]) return nil;
  return [AVCapturePhotoSettings photoSettingsWithFormat:@{AVVideoCodecKey: AVVideoCodecTypeJPEG}];
}

AVCapturePhotoSettings *raw_settings(AVCapturePhotoOutput *output) {
  for (NSNumber *type in output.availableRawPhotoPixelFormatTypes) {
    const OSType pixel = type.unsignedIntValue;
    if (@available(iOS 14.3, *)) {
      if (![AVCapturePhotoOutput isBayerRAWPixelFormat:pixel]) continue;
    }
    return [AVCapturePhotoSettings photoSettingsWithRawPixelFormatType:pixel];
  }
  return nil;
}

bool request_p010(AVCaptureVideoDataOutput *output) {
  NSNumber *format = @(kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange);
  if (![output.availableVideoCVPixelFormatTypes containsObject:format]) return false;
  output.alwaysDiscardsLateVideoFrames = YES;
  output.videoSettings = @{(__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: format};
  return true;
}

bool deliver_jpeg(AVCapturePhoto *photo, CameraSink sink, void *user) {
  if (!photo || photo.isRawPhoto || !sink) return false;
  // Keep the backing NSData alive through the borrowed callback under ARC.
  __attribute__((objc_precise_lifetime)) NSData *data = [photo fileDataRepresentation];
  CMVideoDimensions size = photo.resolvedSettings.photoDimensions;
  return deliver({CameraEncoding::Jpeg, size.width, size.height, 0,
                  {static_cast<const uint8_t *>(data.bytes), data.length, 0}},
                 photo.timestamp, sink, user);
}

bool deliver_raw(AVCapturePhoto *photo, CameraSink sink, void *user) {
  if (!photo || !photo.isRawPhoto || !sink) return false;
  if (@available(iOS 14.3, *)) {
    if (!photo.pixelBuffer || ![AVCapturePhotoOutput isBayerRAWPixelFormat:
            CVPixelBufferGetPixelFormatType(photo.pixelBuffer)]) return false;
  }
  __attribute__((objc_precise_lifetime)) NSData *data = [photo fileDataRepresentation];
  CMVideoDimensions size = photo.resolvedSettings.rawPhotoDimensions;
  return deliver({CameraEncoding::Dng, size.width, size.height, 0,
                  {static_cast<const uint8_t *>(data.bytes), data.length, 0}},
                 photo.timestamp, sink, user);
}

RawPreview prepare_raw_preview(AVCapturePhoto *photo, const RawCalibration &calibration,
                               std::vector<std::uint8_t> &storage) {
  storage.clear();
  if (!photo || !photo.isRawPhoto) return {};
  CVPixelBufferRef buffer = photo.pixelBuffer;
  if (!buffer || CVPixelBufferIsPlanar(buffer)) return {};
  int red = 0;
  switch (CVPixelBufferGetPixelFormatType(buffer)) {
    case kCVPixelFormatType_14Bayer_RGGB: red = 0; break;
    case kCVPixelFormatType_14Bayer_GRBG: red = 1; break;
    case kCVPixelFormatType_14Bayer_GBRG: red = 2; break;
    case kCVPixelFormatType_14Bayer_BGGR: red = 3; break;
    default: return {};
  }
  const auto w = CVPixelBufferGetWidth(buffer), h = CVPixelBufferGetHeight(buffer);
  const auto stride = CVPixelBufferGetBytesPerRow(buffer);
  if (w < 2 || h < 2 || w > 16384 || h > 16384 || stride > INT_MAX ||
      CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
    return {};
  ReadLock lock{buffer};
  Bayer16 sensor{{static_cast<const uint8_t *>(CVPixelBufferGetBaseAddress(buffer)),
                  CVPixelBufferGetDataSize(buffer), static_cast<int>(stride)},
                 static_cast<int>(w), static_cast<int>(h), red, calibration.white, {}, {}};
  std::copy_n(calibration.black, 4, sensor.black);
  std::copy_n(calibration.gains, 3, sensor.gains);
  const int step = 2 * ((std::max(sensor.width, sensor.height) + 2047) / 2048);
  if (!sensor.valid() || step > std::min(sensor.width, sensor.height)) return {};
  const int width = sensor.width / step, height = sensor.height / step;
  storage.resize(static_cast<std::size_t>(width) * height * 6);
  RawPreview preview{storage.data(), storage.size(), width, height, {}};
  std::copy_n(calibration.gains, 3, preview.gains);
  std::copy_n(calibration.matrix, 9, preview.matrix);
  if (!preview.valid() || !sensor.linear_preview(storage.data(), storage.size(), step)) {
    storage.clear();
    return {};
  }
  return preview;
}

bool deliver_hdr(CMSampleBufferRef sample, CameraSink sink, void *user) {
  if (!sample || !sink || !CMSampleBufferDataIsReady(sample)) return false;
  auto buffer = CMSampleBufferGetImageBuffer(sample);
  if (!buffer || CVPixelBufferGetPixelFormatType(buffer) !=
                     kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange ||
      CVPixelBufferGetPlaneCount(buffer) != 2) return false;
  auto transfer = CVBufferGetAttachment(buffer, kCVImageBufferTransferFunctionKey, nullptr);
  auto primaries = CVBufferGetAttachment(buffer, kCVImageBufferColorPrimariesKey, nullptr);
  if (!transfer || !primaries || !CFEqual(primaries, kCVImageBufferColorPrimaries_ITU_R_2020))
    return false;
  CameraEncoding format;
  if (CFEqual(transfer, kCVImageBufferTransferFunction_ITU_R_2100_HLG))
    format = CameraEncoding::P010Hlg;
  else if (CFEqual(transfer, kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ))
    format = CameraEncoding::P010Pq;
  else return false;

  const auto w = CVPixelBufferGetWidth(buffer), h = CVPixelBufferGetHeight(buffer);
  if (!w || !h || w > 16384 || h > 16384 ||
      CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
    return false;
  ReadLock lock{buffer};
  const auto plane = [buffer](size_t index) -> VideoPlane {
    const auto rows = CVPixelBufferGetHeightOfPlane(buffer, index);
    const auto stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, index);
    if (!stride || stride > INT_MAX || rows > SIZE_MAX / stride) return {};
    return {static_cast<const uint8_t *>(CVPixelBufferGetBaseAddressOfPlane(buffer, index)),
            rows * stride, static_cast<int>(stride)};
  };
  return deliver({format, static_cast<int>(w), static_cast<int>(h), 0, plane(0), plane(1)},
                 CMSampleBufferGetPresentationTimeStamp(sample), sink, user);
}
} // namespace gUIkits::mobile::ios
