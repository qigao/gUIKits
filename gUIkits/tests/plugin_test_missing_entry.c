#if defined(_WIN32)
__declspec(dllexport)
#endif
int guikits_test_plugin_without_entry(void) {
  return 1;
}
