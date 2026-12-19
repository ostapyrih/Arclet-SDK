// Module start-up code, linked into every .arc: the loader calls __arc_entry with the
// host (os/abi-1.0.md). It binds the interfaces into one ArcSys, runs C++ global
// constructors and then the game's game_main().
#include <arclet/system_api.h>
#include <stddef.h>

extern "C" {
typedef void (*InitFn)(void);
extern InitFn __init_array_start[];
extern InitFn __init_array_end[];

static ArcSys g_sys;
const ArcSys *arc_sys;
int game_main(const ArcSys *sys);

__attribute__((section(".entry.text"), used)) int __arc_entry(const ArcHost *host) {
  // The loader admits only packages of its own ABI major; this guards a host that is not one.
  if (!host || host->abi_major != ARC_ABI_MAJOR || host->size < sizeof(ArcHost) || !host->query) return -1;
  arc_sys_bind(host, &g_sys);
  // The base interfaces are required by every package: a host without them is not a console.
  if (!g_sys.core || !g_sys.display || !g_sys.gfx || !g_sys.text || !g_sys.input || !g_sys.audio ||
      !g_sys.saves || !g_sys.memory || !g_sys.resources)
    return -1;
  arc_sys = &g_sys;
  for (InitFn *f = __init_array_start; f < __init_array_end; f++) (*f)();
  return game_main(&g_sys);
}

// C++ support without a C++ runtime library.
void __cxa_pure_virtual(void) { arc_sys->core->log("pure virtual call"); for (;;) arc_sys->core->delay_ms(1000); }
int atexit(void (*)(void)) { return 0; }  // modules never run global destructors
void *__dso_handle = 0;
}

__attribute__((weak)) void operator delete(void *) noexcept {}
__attribute__((weak)) void operator delete(void *, size_t) noexcept {}
