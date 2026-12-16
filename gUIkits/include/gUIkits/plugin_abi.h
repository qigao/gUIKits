#ifndef GUIKITS_PLUGIN_ABI_H
#define GUIKITS_PLUGIN_ABI_H

#include <stdint.h>

#ifdef _WIN32
#define GUIKITS_PLUGIN_CALL __cdecl
#if defined(GUIKITS_PLUGIN_BUILD)
#define GUIKITS_PLUGIN_EXPORT __declspec(dllexport)
#else
#define GUIKITS_PLUGIN_EXPORT
#endif
#else
#define GUIKITS_PLUGIN_CALL
#if defined(GUIKITS_PLUGIN_BUILD)
#define GUIKITS_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define GUIKITS_PLUGIN_EXPORT
#endif
#endif

#define GUIKITS_PLUGIN_ABI_MAJOR UINT32_C(2)
#define GUIKITS_PLUGIN_ABI_MINOR UINT32_C(0)
#define GUIKITS_PLUGIN_ENTRY_SYMBOL_V2 "guikits_plugin_get_api_v2"
#define GUIKITS_PLUGIN_TIMEOUT_INFINITE UINT64_MAX

typedef uint32_t guikits_plugin_status;

#define GUIKITS_PLUGIN_STATUS_OK UINT32_C(0)
#define GUIKITS_PLUGIN_STATUS_INVALID_ARGUMENT UINT32_C(1)
#define GUIKITS_PLUGIN_STATUS_INVALID_STATE UINT32_C(2)
#define GUIKITS_PLUGIN_STATUS_UNSUPPORTED_ABI UINT32_C(3)
#define GUIKITS_PLUGIN_STATUS_RESOURCE_LIMIT UINT32_C(4)
#define GUIKITS_PLUGIN_STATUS_BUSY UINT32_C(5)
#define GUIKITS_PLUGIN_STATUS_CLOSED UINT32_C(6)
#define GUIKITS_PLUGIN_STATUS_REJECTED UINT32_C(7)
#define GUIKITS_PLUGIN_STATUS_TIMED_OUT UINT32_C(8)
#define GUIKITS_PLUGIN_STATUS_INTERNAL UINT32_C(9)
#define GUIKITS_PLUGIN_STATUS_QUEUE_FULL UINT32_C(10)
#define GUIKITS_PLUGIN_STATUS_STALE UINT32_C(11)

typedef uint32_t guikits_plugin_completion_status;

#define GUIKITS_PLUGIN_COMPLETION_SUCCEEDED UINT32_C(0)
#define GUIKITS_PLUGIN_COMPLETION_FAILED UINT32_C(1)
#define GUIKITS_PLUGIN_COMPLETION_CANCELLED UINT32_C(2)

/*
 * Every view is borrowed and immutable for the duration of the ABI call that
 * receives it. A callee must copy bytes that it retains after returning.
 */
typedef struct guikits_plugin_bytes_view {
  const uint8_t *data;
  uint64_t size;
} guikits_plugin_bytes_view;

/*
 * The caller owns message_data and its capacity. The callee sets message_size
 * to the number of UTF-8 bytes written, excluding a terminator. It never frees
 * or retains the buffer. A zero-capacity buffer is valid for status-only use.
 */
typedef struct guikits_plugin_error_buffer {
  uint32_t struct_size;
  uint32_t reserved0;
  uint8_t *message_data;
  uint64_t message_capacity;
  uint64_t message_size;
  uint64_t reserved[4];
} guikits_plugin_error_buffer;

typedef struct guikits_plugin_operation_descriptor_v2 {
  uint32_t struct_size;
  uint32_t reserved0;
  guikits_plugin_bytes_view name;
  uint64_t max_payload_bytes;
  uint64_t reserved[4];
} guikits_plugin_operation_descriptor_v2;

typedef struct guikits_plugin_service_descriptor_v2 {
  uint32_t struct_size;
  uint32_t operation_count;
  guikits_plugin_bytes_view capability;
  const guikits_plugin_operation_descriptor_v2 *operations;
  uint64_t reserved[4];
} guikits_plugin_service_descriptor_v2;

/* Descriptor storage must remain valid until the plugin library is unloaded. */
typedef struct guikits_plugin_descriptor_v2 {
  uint32_t struct_size;
  uint32_t required_host_minor;
  guikits_plugin_bytes_view plugin_id;
  guikits_plugin_bytes_view plugin_version;
  uint32_t service_count;
  uint32_t reserved0;
  const guikits_plugin_service_descriptor_v2 *services;
  uint64_t reserved[8];
} guikits_plugin_descriptor_v2;

typedef struct guikits_plugin_request_v2 {
  uint32_t struct_size;
  uint32_t reserved0;
  uint64_t token_id;
  uint64_t token_generation;
  uint64_t script_request_id;
  guikits_plugin_bytes_view capability;
  guikits_plugin_bytes_view operation;
  guikits_plugin_bytes_view payload;
  uint64_t reserved[4];
} guikits_plugin_request_v2;

typedef struct guikits_plugin_completion_v2 {
  uint32_t struct_size;
  guikits_plugin_completion_status status;
  uint64_t token_id;
  uint64_t token_generation;
  guikits_plugin_bytes_view payload;
  guikits_plugin_bytes_view error_code;
  guikits_plugin_bytes_view error_message;
  uint64_t reserved[4];
} guikits_plugin_completion_v2;

typedef void guikits_plugin_instance;

/*
 * post_completion may be called concurrently from plugin-owned threads after
 * start succeeds and before join succeeds. On QUEUE_FULL the plugin may retry
 * the same token. All completion views are borrowed only for this call.
 */
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *
                                guikits_plugin_post_completion_v2_fn)(
    void *host_context, const guikits_plugin_completion_v2 *completion,
    guikits_plugin_error_buffer *error);

/* Exact-token, worker-side cooperative stop query. Query does not allocate,
 * block on worker termination, or publish a terminal result. On OK, out is
 * exactly 0 or 1. STALE means unknown/retired token. REJECTED means the
 * request has no native cancellation lease; no v1 compatibility path exists.
 */
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *
                                guikits_plugin_cancel_requested_v2_fn)(
    void *host_context, uint64_t token_id, uint64_t token_generation,
    uint32_t *out_requested, guikits_plugin_error_buffer *error);

typedef struct guikits_host_api_v2 {
  uint32_t struct_size;
  uint32_t abi_major;
  uint32_t abi_minor;
  uint32_t reserved0;
  void *host_context;
  guikits_plugin_post_completion_v2_fn post_completion;
  guikits_plugin_cancel_requested_v2_fn cancel_requested;
  uint64_t reserved[8];
} guikits_host_api_v2;

typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *guikits_plugin_create_v2_fn)(
    const guikits_host_api_v2 *host, guikits_plugin_instance **out_instance,
    guikits_plugin_error_buffer *error);
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *guikits_plugin_start_v2_fn)(
    guikits_plugin_instance *instance, guikits_plugin_error_buffer *error);
/* A successful submit means the plugin copied every request byte it retains. */
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *guikits_plugin_submit_v2_fn)(
    guikits_plugin_instance *instance, const guikits_plugin_request_v2 *request,
    guikits_plugin_error_buffer *error);
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *guikits_plugin_stop_v2_fn)(
    guikits_plugin_instance *instance, guikits_plugin_error_buffer *error);
typedef guikits_plugin_status(GUIKITS_PLUGIN_CALL *guikits_plugin_join_v2_fn)(
    guikits_plugin_instance *instance, uint64_t timeout_ms,
    guikits_plugin_error_buffer *error);
/* destroy is no-fail and is valid only after join succeeds or create unwind. */
typedef void(GUIKITS_PLUGIN_CALL *guikits_plugin_destroy_v2_fn)(
    guikits_plugin_instance *instance);

typedef struct guikits_plugin_api_v2 {
  uint32_t struct_size;
  uint32_t abi_major;
  uint32_t abi_minor;
  uint32_t reserved0;
  const guikits_plugin_descriptor_v2 *descriptor;
  guikits_plugin_create_v2_fn create;
  guikits_plugin_start_v2_fn start;
  guikits_plugin_submit_v2_fn submit;
  guikits_plugin_stop_v2_fn stop;
  guikits_plugin_join_v2_fn join;
  guikits_plugin_destroy_v2_fn destroy;
  uint64_t reserved[8];
} guikits_plugin_api_v2;

typedef const guikits_plugin_api_v2 *(GUIKITS_PLUGIN_CALL *
                                         guikits_plugin_get_api_v2_fn)(void);

#ifdef __cplusplus
extern "C" {
#endif

GUIKITS_PLUGIN_EXPORT const guikits_plugin_api_v2 *GUIKITS_PLUGIN_CALL
guikits_plugin_get_api_v2(void);

#ifdef __cplusplus
}
#endif

#endif
