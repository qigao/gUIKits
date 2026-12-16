#include <gChart/chart_data_service.h>

#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace gChart::api {
namespace {

constexpr std::size_t kMaxChartDataPayloadBytes = 16 * 1024;

struct PendingJob {
  gUIkits::ApplicationRequestToken token;
  std::string operation;
  std::string payload;
  std::shared_ptr<const gUIkits::ApplicationServiceCancellationLease> cancellation;
  gUIkits::IApplicationServiceCompletionSink* sink = nullptr;
};

}  // namespace

struct ChartDataService::Impl {
  ChartDataProvider provider;
  std::size_t max_queue = 64;
  std::mutex mutex;
  std::condition_variable cv;
  std::deque<PendingJob> queue;
  bool stopping = false;
  std::thread worker;

  Impl(ChartDataProvider cb, std::size_t queue_limit)
      : provider(std::move(cb)), max_queue(queue_limit == 0 ? 1 : queue_limit) {
    worker = std::thread([this]() { run(); });
  }

  ~Impl() { stop(); }

  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (stopping) return;
      stopping = true;
    }
    cv.notify_all();
    if (worker.joinable()) {
      worker.join();
    }
  }

  void run() {
    for (;;) {
      PendingJob job;
      {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [this]() { return stopping || !queue.empty(); });
        if (queue.empty()) {
          if (stopping) return;
          continue;
        }
        job = std::move(queue.front());
        queue.pop_front();
      }

      const auto is_cancelled = [this, &job]() -> bool {
        if (job.cancellation && job.cancellation->requested()) return true;
        std::lock_guard<std::mutex> lock(mutex);
        return stopping;
      };

      gUIkits::ApplicationCompletion completion;
      completion.token = job.token;

      if (is_cancelled()) {
        completion.status = gUIkits::ApplicationCompletionStatus::Cancelled;
        completion.error_code = "cancelled";
        completion.error_message = "Chart data request was cancelled";
      } else {
        try {
          const ChartDataResponse response =
              provider(job.operation, job.payload, is_cancelled);
          if (is_cancelled()) {
            completion.status = gUIkits::ApplicationCompletionStatus::Cancelled;
            completion.error_code = "cancelled";
            completion.error_message = "Chart data request was cancelled";
          } else if (!response.ok) {
            completion.status = gUIkits::ApplicationCompletionStatus::Failed;
            completion.error_code =
                response.error_code.empty() ? "provider_error" : response.error_code;
            completion.error_message =
                response.error_message.empty() ? "Chart data provider failed" : response.error_message;
          } else if (response.rows_json.size() > kMaxChartDataPayloadBytes) {
            completion.status = gUIkits::ApplicationCompletionStatus::Failed;
            completion.error_code = "payload_too_large";
            completion.error_message = "Chart data response exceeds 16 KiB limit";
          } else {
            completion.status = gUIkits::ApplicationCompletionStatus::Succeeded;
            completion.payload = response.rows_json;
          }
        } catch (const std::exception& error) {
          completion.status = gUIkits::ApplicationCompletionStatus::Failed;
          completion.error_code = "provider_exception";
          completion.error_message = error.what();
        } catch (...) {
          completion.status = gUIkits::ApplicationCompletionStatus::Failed;
          completion.error_code = "provider_exception";
          completion.error_message = "Chart data provider threw an unknown exception";
        }
      }

      if (job.sink) {
        (void)job.sink->try_post(completion);
      }
    }
  }
};

ChartDataService::ChartDataService(ChartDataProvider provider, std::size_t max_queue) {
  if (!provider) {
    throw std::invalid_argument("ChartDataService requires a non-empty provider callback");
  }
  impl_ = std::make_unique<Impl>(std::move(provider), max_queue);
}

ChartDataService::~ChartDataService() = default;

void ChartDataService::stop() {
  if (impl_) impl_->stop();
}

gUIkits::ApplicationServiceDescriptor ChartDataService::descriptor() {
  gUIkits::ApplicationServiceDescriptor desc;
  desc.capability = std::string(kChartDataCapability);
  desc.operations = {
      {std::string(kChartDataOpFetch), kMaxChartDataPayloadBytes},
      {std::string(kChartDataOpPoll), kMaxChartDataPayloadBytes},
  };
  return desc;
}

gUIkits::ApplicationServiceSubmitResult ChartDataService::try_submit(
    const gUIkits::ApplicationServiceRequest& request,
    gUIkits::IApplicationServiceCompletionSink& completion_sink) {
  if (request.capability != kChartDataCapability ||
      (request.operation != kChartDataOpFetch && request.operation != kChartDataOpPoll)) {
    return {{gUIkits::ApplicationServiceSubmitErrorCode::InvalidRequest,
             "Unsupported chart.data/1 operation"}};
  }

  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->stopping) {
    return {{gUIkits::ApplicationServiceSubmitErrorCode::Closed,
             "ChartDataService is stopped"}};
  }
  if (impl_->queue.size() >= impl_->max_queue) {
    return {{gUIkits::ApplicationServiceSubmitErrorCode::Busy,
             "ChartDataService queue is full"}};
  }
  impl_->queue.push_back(PendingJob{
      request.token,
      request.operation,
      request.payload,
      request.cancellation,
      &completion_sink,
  });
  impl_->cv.notify_one();
  return {};
}

gUIkits::ApplicationServiceRegistryResult register_chart_data_service(
    gUIkits::ApplicationServiceRegistryBuilder& builder,
    std::shared_ptr<ChartDataService> service) {
  return builder.register_service(ChartDataService::descriptor(), std::move(service));
}

}  // namespace gChart::api
