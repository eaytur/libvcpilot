#pragma once

#if defined(_WIN32) && defined(VCPILOT_SHARED)
#  if defined(VCPILOT_BUILDING)
#    define VCPILOT_API __declspec(dllexport)
#  else
#    define VCPILOT_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && defined(VCPILOT_SHARED)
#  define VCPILOT_API __attribute__((visibility("default")))
#else
#  define VCPILOT_API
#endif
