// Start-up code of a driver module (.arc of kind "driver"): the OS calls
// __arc_entry once after loading; it runs C++ global constructors and returns
// the driver's table from arc_driver_main (render3d.h).
#include <arclet/render3d.h>
#include <stddef.h>

extern "C" {
typedef void (*InitFn)(void);
extern InitFn __init_array_start[];
extern InitFn __init_array_end[];

const ArcRender3d *arc_driver_main(const ArcDriverHost *host);

__attribute__((section(".entry.text"), used)) const ArcRender3d *__arc_entry(const ArcDriverHost *host) {
  for (InitFn *f = __init_array_start; f < __init_array_end; f++) (*f)();
  return arc_driver_main(host);
}

// C++ support without a C++ runtime library.
void __cxa_pure_virtual(void) { for (;;) {} }
int atexit(void (*)(void)) { return 0; }  // modules never run global destructors
void *__dso_handle = 0;
}

__attribute__((weak)) void operator delete(void *) noexcept {}
__attribute__((weak)) void operator delete(void *, size_t) noexcept {}
