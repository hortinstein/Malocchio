#pragma once
// Applied only to the two native networking translation units. The upstream
// Emscripten SDL helpers run handlers inline and use no-op locks. A network
// pump must be able to run during loading, and to join when leaving a game.
#include <mutex>
#include <thread>
#include "utils/sdl_thread.h"
#include "utils/sdl_mutex.h"

namespace devilution {
using BrowserNetMutex = std::recursive_mutex;
using BrowserNetThread = std::thread;
namespace browser_net_thread = std::this_thread;
}
#define SdlThread BrowserNetThread
#define SdlMutex BrowserNetMutex
#define this_sdl_thread browser_net_thread
