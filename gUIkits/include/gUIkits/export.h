#pragma once

// The desktop host and script adapter are separate from the UI runtime.
#if defined(_WIN32)
#  if defined(GUIKITS_BUILD)
#    define GUIKITS_API __declspec(dllexport)
#  else
#    define GUIKITS_API __declspec(dllimport)
#  endif
#  if defined(GUIKITS_HOST_STATIC)
#    define GUIKITS_HOST_API
#  elif defined(GUIKITS_HOST_BUILD)
#    define GUIKITS_HOST_API __declspec(dllexport)
#  else
#    define GUIKITS_HOST_API __declspec(dllimport)
#  endif
#  if defined(GUIKITS_TOAD_BUILD)
#    define GUIKITS_TOAD_API __declspec(dllexport)
#  else
#    define GUIKITS_TOAD_API __declspec(dllimport)
#  endif
#else
#  define GUIKITS_API
#  define GUIKITS_HOST_API
#  define GUIKITS_TOAD_API
#endif
