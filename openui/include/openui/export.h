#pragma once

// Shared desktop SDK. Public data records use the consumer's C++ ABI.
#if defined(_WIN32)
#  if defined(OPENUI_BUILD)
#    define OPENUI_API __declspec(dllexport)
#  else
#    define OPENUI_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define OPENUI_API __attribute__((visibility("default")))
#else
#  define OPENUI_API
#endif
