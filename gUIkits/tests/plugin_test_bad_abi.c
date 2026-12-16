#define GUIKITS_PLUGIN_BUILD
#include <gUIkits/plugin_abi.h>

static const guikits_plugin_api_v2 bad_api = {
    sizeof(guikits_plugin_api_v2),
    99u,
    0u,
    0u,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    {0}};

GUIKITS_PLUGIN_EXPORT const guikits_plugin_api_v2 *GUIKITS_PLUGIN_CALL guikits_plugin_get_api_v2(void) {
  return &bad_api;
}
