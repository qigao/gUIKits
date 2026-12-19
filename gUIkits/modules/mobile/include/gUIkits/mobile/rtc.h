#pragma once

#include <gUIkits/mobile/media.h>
#include <turbo_rtc_client.h>

namespace gUIkits::mobile {

// Read only on the same control worker that drives the publisher.
// Preparing codecs and tracks alone does not establish transport.
inline MediaStatus publisher_status(turbo_rtc_client_t *client) {
  if (!client) return MediaStatus::NoHost;
  turbo_rtc_client_snapshot_t snapshot{};
  turbo_rtc_client_snapshot_init(&snapshot);
  if (turbo_rtc_client_snapshot(client, &snapshot) != TURBO_RTC_CLIENT_OK)
    return MediaStatus::Unavailable;
  switch (snapshot.state) {
  case TURBO_RTC_CLIENT_CREATED: return MediaStatus::Idle;
  case TURBO_RTC_CLIENT_PREPARED: return MediaStatus::Ready;
  case TURBO_RTC_CLIENT_NEGOTIATING:
  case TURBO_RTC_CLIENT_CONNECTING: return MediaStatus::Connecting;
  case TURBO_RTC_CLIENT_CONNECTED:
    return snapshot.connected && snapshot.session_active ? MediaStatus::Active
                                                         : MediaStatus::Disconnected;
  case TURBO_RTC_CLIENT_DRAINING:
  case TURBO_RTC_CLIENT_CLOSED: return MediaStatus::Disconnected;
  default: return MediaStatus::Unavailable;
  }
}

} // namespace gUIkits::mobile
