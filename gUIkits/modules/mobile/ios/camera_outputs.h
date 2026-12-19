#pragma once

#import <AVFoundation/AVFoundation.h>
#include <gUIkits/mobile/camera_output.h>
#include <gUIkits/mobile/bayer16.h>

namespace gUIkits::mobile::ios {
// The app owns AVCaptureSession, permissions and delegate lifetime. Call these
// after attaching the output and selecting the device format on the session queue.
AVCapturePhotoSettings *jpeg_settings(AVCapturePhotoOutput *output);
// Bayer RAW only. Returns nil when the connected device has no matching format.
AVCapturePhotoSettings *raw_settings(AVCapturePhotoOutput *output);
// Calibration is per capture. Levels are in the same units as the stored
// sensor words. Supply white-balanced sensor RGB to linear sRGB by column.
struct RawCalibration {
  int white, black[4];
  float gains[3], matrix[9];
};

// The returned view borrows storage, never the photo or its pixel buffer.
// Reject unsupported layouts independently of the original DNG delivery.
RawPreview prepare_raw_preview(AVCapturePhoto *photo, const RawCalibration &calibration,
                               std::vector<std::uint8_t> &storage);
bool request_p010(AVCaptureVideoDataOutput *output);

// Call from the photo and sample delegates. The view expires when sink returns.
using CameraSink = void (*)(const CameraOutput &frame, void *user);
bool deliver_jpeg(AVCapturePhoto *photo, CameraSink sink, void *user);
bool deliver_raw(AVCapturePhoto *photo, CameraSink sink, void *user);
bool deliver_hdr(CMSampleBufferRef sample, CameraSink sink, void *user);
} // namespace gUIkits::mobile::ios
