#pragma once

// Optional Tracy profiling instrumentation for the GUI. Build with
// --tracy=y to enable it; otherwise the
// macros compile down to nothing.
#if defined(OPENVLSI_ENABLE_TRACY) && defined(TRACY_ENABLE)
#include <tracy/Tracy.hpp>
#define OPENVLSI_TRACY_ZONE(name) ZoneScopedN(name)
#define OPENVLSI_TRACY_FRAME() FrameMark
#else
#define OPENVLSI_TRACY_ZONE(name)
#define OPENVLSI_TRACY_FRAME()
#endif
