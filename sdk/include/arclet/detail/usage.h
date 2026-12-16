#pragma once
#include <stdint.h>

// Local labels add no instruction, data or relocation. They live in the
// caller's section, so --gc-sections also removes unreachable markers.
#if defined(ARCLET_TRACK_USAGE) && defined(__XTENSA__) && defined(__GNUC__)
#define ARCLET_MARK_USE(tag) __asm__ volatile ("__arclet_v1_" #tag "_%=:" : :)
// Propagate constant masks even under -Os, which can otherwise turn several
// calls into a single out-of-line wrapper taking a dynamic mask.
#define ARCLET_INPUT_INLINE inline __attribute__((always_inline))
namespace arc::detail {
ARCLET_INPUT_INLINE void markButtons(uint16_t buttons) {
  if (__builtin_constant_p(buttons))
    __asm__ volatile ("__arclet_v1_buttons_%0_%=:" :: "i" (unsigned(buttons)));
  else
    ARCLET_MARK_USE(dynamic);
}
}
#define ARCLET_MARK_BUTTONS(mask) ::arc::detail::markButtons(mask)
#else
#define ARCLET_MARK_USE(tag) ((void)0)
#define ARCLET_MARK_BUTTONS(mask) ((void)0)
#define ARCLET_INPUT_INLINE inline
#endif
