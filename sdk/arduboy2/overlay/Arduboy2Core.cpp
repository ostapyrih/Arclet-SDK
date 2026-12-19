// Arclet backend for Arduboy2Core.
#include "Arduboy2Core.h"

volatile uint8_t arc_fake_reg;
const uint8_t Arduboy2Core::lcdBootProgram[] = {0};

void Arduboy2Core::idle() { arc_sys->core->delay_ms(1); }  // AVR sleeps until the next 1 ms tick

uint8_t Arduboy2Core::buttonsState() {
  arc_sys->input->update();
  const uint16_t h = arc_sys->input->held();
  uint8_t s = 0;
  if (h & ARC_BTN_UP) s |= UP_BUTTON;
  if (h & ARC_BTN_DOWN) s |= DOWN_BUTTON;
  if (h & ARC_BTN_LEFT) s |= LEFT_BUTTON;
  if (h & ARC_BTN_RIGHT) s |= RIGHT_BUTTON;
  if (h & ARC_BTN_A) s |= A_BUTTON;
  if (h & ARC_BTN_B) s |= B_BUTTON;
  return s;
}

// The Arduboy screen is a 128x64 page-layout bitmap (8 rows a byte). It is drawn as a
// 4-bpp surface on a 128x64 canvas, which the console shows at the scale that fits its
// panel, dithered on a mono one.
namespace {
arc::Surface s_screen;
bool s_open = false;
bool screen() {
  if (s_open) return s_screen.image != 0;
  s_open = true;
  if (arc::openCanvas(128, 64, 128, 64, 1u << ARC_CANVAS_INDEX4) != 0) return false;
  return s_screen.create(128, 64, ARC_PIXELS_INDEX4);
}
void present(const uint8_t *image) {
  if (!screen()) return;
  uint8_t *row = s_screen.pixels;
  const int stride = s_screen.stride();
  for (int y = 0; y < 64; y++, row += stride) {
    const uint8_t *page = image + (y >> 3) * 128;
    const uint8_t bit = uint8_t(1 << (y & 7));
    for (int x = 0; x < 128; x += 2)
      row[x >> 1] = uint8_t((page[x] & bit ? 0x70 : 0) | (page[x + 1] & bit ? 0x07 : 0));
  }
  s_screen.touch();
  s_screen.draw(0, 0);
  arc::endFrame();
}
}  // namespace

void Arduboy2Core::paintScreen(const uint8_t *image) { present(image); }

void Arduboy2Core::paintScreen(uint8_t image[], bool clear) {
  present(image);  // copies the frame before returning
  if (clear) memset(image, 0, WIDTH * HEIGHT / 8);
}

void Arduboy2Core::blank() {
  static uint8_t zero[WIDTH * HEIGHT / 8];
  present(zero);
}

unsigned long Arduboy2Core::generateRandomSeed() { return arc_sys->core->random32(); }
