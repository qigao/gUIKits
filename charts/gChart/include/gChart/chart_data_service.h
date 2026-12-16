#pragma once

#include <gUIkits/service_registry.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace gChart::api {

inline constexpr std::string_view kChartDataCapability = "chart.data/1";
inline constexpr std::string_view kChartDataOpFetch = "fetch";
inline constexpr std::string_view kChartDataOpPoll = "poll";

/// Result returned by a ChartDataProvider on the service worker thread.
struct ChartDataResponse {
  bool ok = true;
  /// ECharts JSON option/patch payload suitable for writing to `<chart>` `data-chart-option`.
  std::string rows_json;
  std::string error_code;
  std::string error_message;

  static ChartDataResponse success(std::string json) {
    return {true, std::move(json), {}, {}};
  }

  static ChartDataResponse failure(std::string code, std::string message) {
    return {false, {}, std::move(code), std::move(message)};
  }
};

/// Callback invoked on ChartDataService's worker thread for `fetch` / `poll`.
using ChartDataProvider = std::function<ChartDataResponse(
    std::string_view operation,
    std::string_view payload,
    const std::function<bool()>& is_cancelled)>;

/// Reusable async native `chart.data/1` service endpoint for Toad controllers.
///
/// Toad scripts emit `commands` with `capability: "chart.data/1"` and
/// `operation: "fetch"` or `"poll"`, then apply `value.payload` to
/// `data-chart-option` inside `on_service_completion(value)`.
class ChartDataService final : public gUIkits::IApplicationServiceEndpoint {
public:
  explicit ChartDataService(ChartDataProvider provider, std::size_t max_queue = 64);
  ~ChartDataService() override;

  ChartDataService(const ChartDataService&) = delete;
  ChartDataService& operator=(const ChartDataService&) = delete;

  static gUIkits::ApplicationServiceDescriptor descriptor();

  /// Stop accepting new requests and join the worker thread. Idempotent.
  void stop();

  gUIkits::ApplicationServiceSubmitResult try_submit(
      const gUIkits::ApplicationServiceRequest& request,
      gUIkits::IApplicationServiceCompletionSink& completion_sink) override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

gUIkits::ApplicationServiceRegistryResult register_chart_data_service(
    gUIkits::ApplicationServiceRegistryBuilder& builder,
    std::shared_ptr<ChartDataService> service);

}  // namespace gChart::api
