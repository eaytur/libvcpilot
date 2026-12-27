#pragma once

// The one place that sets up <windows.h>.
#ifndef UNICODE
#  define UNICODE
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
