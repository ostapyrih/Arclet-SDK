/* Arclet SDK: the header a native game includes.
 *
 *   #include <arclet/arclet.h>
 *   extern "C" int game_main(const SystemApi *sys) { ... }
 *
 * `arc_sys` is the same SystemApi pointer, set before game_main runs (sdk/runtime/crt.cpp),
 * so helper functions do not need it passed around. The C++ namespace `arc` below
 * only shortens the calls; it adds no code of its own.
 */
#ifndef ARCLET_ARCLET_H
#define ARCLET_ARCLET_H
#include <arclet/system_api.h>

#ifdef __cplusplus
extern "C" {
#endif
extern const SystemApi *arc_sys;
#ifdef __cplusplus
}

#include <arclet/detail/usage.h>

namespace arc {
inline const SystemApi &sys() { return *arc_sys; }
inline int networkStatus() { ARCLET_MARK_USE(networkStatus); return arc_network_status(arc_sys); }
struct Achievement {
  const char *code, *title;
  uint32_t goal;
  int32_t progress(uint32_t value) const {
    ARCLET_MARK_USE(achievement);
    if (!(sys().caps()->flags & ARC_CAP_ACHIEVEMENTS)) return -1;
    return sys().achievement(code, title, goal, value > goal ? goal : value);
  }
  int32_t unlock() const { return progress(goal); }
};
inline int32_t local(ArcLocal &info, int32_t op = ARC_LOCAL_POLL, uint32_t arg = 0) {
  ARCLET_MARK_USE(local);
  if (!(sys().caps()->flags & ARC_CAP_LOCAL)) return -1;
  return sys().local(op, arg, &info);
}
inline int32_t match(ArcLocal &state, int32_t op = ARC_MATCH_POLL) {
  ARCLET_MARK_USE(match);
  if (!(sys().caps()->flags & ARC_CAP_MATCH)) return -1;
  return sys().local(op, 0, &state);
}
// frame loop
inline void frameRate(uint32_t fps) { arc_sys->set_frame_rate(fps); }
inline uint32_t nextFrame() { return arc_sys->next_frame(); }
inline bool running() { return !arc_sys->should_exit(); }
// input
ARCLET_INPUT_INLINE bool held(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->buttons_held() & b;
}
ARCLET_INPUT_INLINE bool pressed(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->buttons_pressed() & b;
}
ARCLET_INPUT_INLINE bool released(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->buttons_released() & b;
}
ARCLET_INPUT_INLINE bool repeat(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->buttons_repeat() & b;
}
// graphics
inline int width() { return arc_sys->gfx_width(); }
inline int height() { return arc_sys->gfx_height(); }
inline void clear(uint32_t c) { arc_sys->gfx_clear(c); }
inline void pixel(int x, int y, uint32_t c) { arc_sys->gfx_pixel(x, y, c); }
inline void line(int x0, int y0, int x1, int y1, uint32_t c) { arc_sys->gfx_line(x0, y0, x1, y1, c); }
inline void rect(int x, int y, int w, int h, uint32_t c) { arc_sys->gfx_rect(x, y, w, h, c); }
inline void fillRect(int x, int y, int w, int h, uint32_t c) { arc_sys->gfx_fill_rect(x, y, w, h, c); }
inline void circle(int x, int y, int r, uint32_t c) { arc_sys->gfx_circle(x, y, r, c); }
inline void fillCircle(int x, int y, int r, uint32_t c) { arc_sys->gfx_fill_circle(x, y, r, c); }
inline void camera(int x, int y) { arc_sys->gfx_camera(x, y); }
inline void endFrame() { arc_sys->gfx_end_frame(); }
// images: register once (image() returns the same handle for the same data), draw by handle
inline int32_t image(const ArcSprite &s) { return arc_sys->gfx_image(&s); }
inline void draw(int32_t image, uint32_t frame, int x, int y, uint32_t flags = 0) {
  arc_sys->gfx_draw(image, frame, x, y, flags);
}
inline void draw(const ArcSprite &s, uint32_t frame, int x, int y, uint32_t flags = 0) {
  arc_sys->gfx_draw(arc_sys->gfx_image(&s), frame, x, y, flags);
}
inline void tilemap(int32_t tiles, const ArcTilemap &m, int x, int y) { arc_sys->gfx_tilemap(tiles, &m, x, y); }
inline void tilemap(const ArcSprite &tiles, const ArcTilemap &m, int x, int y) {
  arc_sys->gfx_tilemap(arc_sys->gfx_image(&tiles), &m, x, y);
}
// A game's own pixels: write them, touch(), then draw it like an image.
struct Surface {
  int32_t image = 0;
  uint8_t *pixels = nullptr;
  int w = 0, h = 0, format = 0;
  bool create(int width, int height, int pixel_format, uint32_t transparent = ARC_NO_COLOR) {
    release();
    image = arc_sys->gfx_surface(width, height, pixel_format, transparent, &pixels);
    if (image <= 0) { image = 0; pixels = nullptr; return false; }
    w = width; h = height; format = pixel_format;
    return true;
  }
  int stride() const { return (w * format + 7) / 8; }
  uint16_t *rgb565() const { return format == ARC_PIXELS_RGB565 ? reinterpret_cast<uint16_t *>(pixels) : nullptr; }
  void touch() const { if (image) arc_sys->gfx_touch(image); }
  void draw(int x, int y, uint32_t flags = 0) const { if (image) arc_sys->gfx_draw(image, 0, x, y, flags); }
  void release() {
    if (image) arc_sys->gfx_release(image);
    image = 0; pixels = nullptr;
  }
};
inline int32_t effect(uint32_t fx, uint32_t strength) { return arc_sys->gfx_effect(fx, strength); }
inline void tag(uint32_t t) { arc_sys->gfx_tag(t); }
inline uint32_t pick(int x, int y) { return arc_sys->gfx_pick(x, y); }
// text: fonts are resources too; ARC_FONT_* are built in
inline int32_t addFont(const ArcFont &f) { return arc_sys->gfx_font(&f); }
inline void font(int32_t font) { arc_sys->text_font(font); }
inline const ArcFont *fontData(int32_t font) { return arc_sys->font_data(font); }
inline int text(const char *s, int x, int y, uint32_t c, uint32_t align = ARC_ALIGN_LEFT) { return arc_sys->text_draw(s, x, y, c, align); }
inline const char *tr(const ArcStrings &t, uint32_t id) { return arc_sys->tr(&t, id); }
// sound
inline void note(uint32_t ch, uint32_t wave, uint32_t hz, uint32_t vol, uint32_t ms) {
  ARCLET_MARK_USE(audio);
  arc_sys->snd_note(ch, wave, hz, vol, ms);
}
inline void music(const ArcSong &s) { ARCLET_MARK_USE(audio); arc_sys->music_play(&s); }
inline void rumble(uint32_t ms) { ARCLET_MARK_USE(rumble); arc_sys->rumble(ms); }
// saves
template <class T> bool saveRead(const char *name, T &value) {
  return arc_sys->named_save_read(name, 0, &value, sizeof value) == int32_t(sizeof value);
}
template <class T> bool saveWrite(const char *name, const T &value) {
  return arc_save_write(arc_sys, name, &value, sizeof value) == 0;
}
}  // namespace arc
#endif
#endif /* ARCLET_ARCLET_H */
