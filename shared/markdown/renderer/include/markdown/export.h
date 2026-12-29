#pragma once

// Shared desktop SDK. Public data records use the consumer's C++ ABI.
#if defined(_WIN32)
#  if defined(GUIKITS_MARKDOWN_BUILD)
#    define GUIKITS_MARKDOWN_API __declspec(dllexport)
#  else
#    define GUIKITS_MARKDOWN_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define GUIKITS_MARKDOWN_API __attribute__((visibility("default")))
#else
#  define GUIKITS_MARKDOWN_API
#endif
