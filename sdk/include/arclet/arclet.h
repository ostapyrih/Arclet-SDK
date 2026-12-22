/* Arclet SDK: the header a native game includes.
 *
 *   #include <arclet/arclet.h>
 *   extern "C" int game_main(const ArcSys *sys) { ... }
 *
 * The start-up code (sdk/runtime/crt.cpp) binds every interface the console offers into
 * one ArcSys before game_main runs; `arc_sys` points at it, so helpers need no argument.
 * An interface the console does not have is a null pointer. The C++ namespace `arc`
 * below only shortens the calls; it adds no code of its own.
 */
#ifndef ARCLET_ARCLET_H
#define ARCLET_ARCLET_H
#include <arclet/system_api.h>

#ifdef __cplusplus
extern "C" {
#endif
extern const ArcSys *arc_sys;
/* Opens a canvas of at least min_w x min_h (at most max_w x max_h, 0 = no limit) in one of
   `formats` (1 << ARC_CANVAS_*), shown at the largest integer scale that fits the panel.
   0 on success; mode, when not null, gets the canvas that was opened. */
static inline int32_t arc_canvas_open(const ArcSys *sys, uint16_t min_w, uint16_t min_h, uint16_t max_w,
                                      uint16_t max_h, uint16_t formats, ArcCanvasMode *mode) {
  ArcCanvasRequest request;
  ArcCanvasMode chosen;
  int32_t r;
  request.min_w = min_w; request.min_h = min_h; request.max_w = max_w; request.max_h = max_h;
  request.formats = formats; request.policy = ARC_CANVAS_FIT; request.reserved = 0;
  r = sys->display->choose(&request, &chosen);
  if (r) return r;
  r = sys->display->open(&chosen);
  if (!r && mode) *mode = chosen;
  return r;
}
#ifdef __cplusplus
}

#include <arclet/detail/usage.h>

namespace arc {
inline const ArcSys &sys() { return *arc_sys; }
inline int networkStatus() { ARCLET_MARK_USE(networkStatus); return arc_network_status(arc_sys); }
inline const ArcCaps &caps() { return *arc_sys->core->caps(); }
inline bool monoPanel() {
  ArcDisplayInfo d{};
  arc_sys->display->info(&d);
  return d.panel == ARC_PANEL_MONO;
}
// The classic canvas: 128x64 on a mono panel, up to 160x120 on a colour one, 16 colours.
inline int32_t openCanvas(uint16_t min_w = 128, uint16_t min_h = 64, uint16_t max_w = 160, uint16_t max_h = 120,
                          uint16_t formats = 1u << ARC_CANVAS_INDEX4 | 1u << ARC_CANVAS_INDEX8) {
  return arc_canvas_open(arc_sys, min_w, min_h, max_w, max_h, formats, nullptr);
}
struct Achievement {
  const char *code, *title;
  uint32_t goal;
  int32_t progress(uint32_t value) const {
    ARCLET_MARK_USE(achievement);
    if (!arc_sys->achievements) return -1;
    return arc_sys->achievements->progress(code, title, goal, value > goal ? goal : value);
  }
  int32_t unlock() const { return progress(goal); }
};
// Local play over the console's radio: -1 when the console has none.
namespace local {
inline int32_t host(ArcLocal &s, uint32_t channel) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->host(channel, &s) : -1; }
inline int32_t scan(ArcLocal &s, uint32_t channel) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->scan(channel, &s) : -1; }
inline int32_t join(ArcLocal &s, uint32_t room) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->join(room, &s) : -1; }
inline int32_t ready(ArcLocal &s, bool ready = true) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->ready(ready, &s) : -1; }
inline int32_t start(ArcLocal &s) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->start(&s) : -1; }
inline int32_t poll(ArcLocal &s) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->poll(&s) : -1; }
inline int32_t send(ArcLocal &s) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->send(&s) : -1; }
inline int32_t leave(ArcLocal &s) { ARCLET_MARK_USE(local); return arc_sys->local ? arc_sys->local->leave(&s) : -1; }
}  // namespace local
// An online match the console joined (Sessions, Matchmaking): -1 when there is none.
namespace match {
inline int32_t poll(ArcLocal &s) { ARCLET_MARK_USE(match); return arc_sys->online ? arc_sys->online->match_poll(&s) : -1; }
inline int32_t send(ArcLocal &s) { ARCLET_MARK_USE(match); return arc_sys->online ? arc_sys->online->match_send(&s) : -1; }
}  // namespace match
// frame loop
inline void frameRate(uint32_t fps) { arc_sys->core->set_frame_rate(fps); }
inline uint32_t nextFrame() { return arc_sys->core->next_frame(); }
inline bool running() { return !arc_sys->core->should_exit(); }
// input
ARCLET_INPUT_INLINE bool held(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->input->held() & b;
}
ARCLET_INPUT_INLINE bool pressed(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->input->pressed() & b;
}
ARCLET_INPUT_INLINE bool released(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->input->released() & b;
}
ARCLET_INPUT_INLINE bool repeat(uint16_t b) {
  ARCLET_MARK_BUTTONS(b);
  return arc_sys->input->repeat() & b;
}
inline ArcPointer pointer() {
  ArcPointer p{};
  arc_sys->input->pointer(&p);
  return p;
}
// graphics
inline int width() { return arc_sys->gfx->width(); }
inline int height() { return arc_sys->gfx->height(); }
inline void clear(uint32_t c) { arc_sys->gfx->clear(c); }
inline void pixel(int x, int y, uint32_t c) { arc_sys->gfx->pixel(x, y, c); }
inline void line(int x0, int y0, int x1, int y1, uint32_t c) { arc_sys->gfx->line(x0, y0, x1, y1, c); }
inline void rect(int x, int y, int w, int h, uint32_t c) { arc_sys->gfx->rect(x, y, w, h, c); }
inline void fillRect(int x, int y, int w, int h, uint32_t c) { arc_sys->gfx->fill_rect(x, y, w, h, c); }
inline void circle(int x, int y, int r, uint32_t c) { arc_sys->gfx->circle(x, y, r, c); }
inline void fillCircle(int x, int y, int r, uint32_t c) { arc_sys->gfx->fill_circle(x, y, r, c); }
inline void camera(int x, int y) { arc_sys->gfx->camera(x, y); }
inline void endFrame() { arc_sys->gfx->end_frame(); }
// images: register once (image() returns the same handle for the same data), draw by handle
inline int32_t image(const ArcSprite &s) { return arc_sys->gfx->image(&s); }
inline void draw(int32_t image, uint32_t frame, int x, int y, uint32_t flags = 0) {
  arc_sys->gfx->draw(image, frame, x, y, flags);
}
inline void draw(const ArcSprite &s, uint32_t frame, int x, int y, uint32_t flags = 0) {
  arc_sys->gfx->draw(arc_sys->gfx->image(&s), frame, x, y, flags);
}
inline void tilemap(int32_t tiles, const ArcTilemap &m, int x, int y) { arc_sys->gfx->tilemap(tiles, &m, x, y); }
inline void tilemap(const ArcSprite &tiles, const ArcTilemap &m, int x, int y) {
  arc_sys->gfx->tilemap(arc_sys->gfx->image(&tiles), &m, x, y);
}
// A game's own pixels: write them, touch(), then draw it like an image.
struct Surface {
  int32_t image = 0;
  uint8_t *pixels = nullptr;
  int w = 0, h = 0, format = 0;
  bool create(int width, int height, int pixel_format, uint32_t transparent = ARC_NO_COLOR) {
    release();
    image = arc_sys->gfx->surface(width, height, pixel_format, transparent, &pixels);
    if (image <= 0) { image = 0; pixels = nullptr; return false; }
    w = width; h = height; format = pixel_format;
    return true;
  }
  int stride() const { return (w * format + 7) / 8; }
  uint16_t *rgb565() const { return format == ARC_PIXELS_RGB565 ? reinterpret_cast<uint16_t *>(pixels) : nullptr; }
  void touch() const { if (image) arc_sys->gfx->touch(image); }
  void draw(int x, int y, uint32_t flags = 0) const { if (image) arc_sys->gfx->draw(image, 0, x, y, flags); }
  void release() {
    if (image) arc_sys->gfx->release(image);
    image = 0; pixels = nullptr;
  }
};
inline int32_t effect(uint32_t fx, uint32_t strength) { return arc_sys->gfx->effect(fx, strength); }
inline void tag(uint32_t t) { arc_sys->gfx->tag(t); }
inline uint32_t pick(int x, int y) { return arc_sys->gfx->pick(x, y); }
// text: fonts are resources too; ARC_FONT_* are built in
inline int32_t addFont(const ArcFont &f) { return arc_sys->text->font(&f); }
inline void font(int32_t font) { arc_sys->text->use(font); }
inline const ArcFont *fontData(int32_t font) { return arc_sys->text->font_data(font); }
inline int text(const char *s, int x, int y, uint32_t c, uint32_t align = ARC_ALIGN_LEFT) { return arc_sys->text->draw(s, x, y, c, align); }
inline const char *tr(const ArcStrings &t, uint32_t id) { return arc_sys->text->tr(&t, id); }
// sound
inline void note(uint32_t ch, uint32_t wave, uint32_t hz, uint32_t vol, uint32_t ms) {
  ARCLET_MARK_USE(audio);
  arc_sys->audio->note(ch, wave, hz, vol, ms);
}
inline void music(const ArcSong &s) { ARCLET_MARK_USE(audio); arc_sys->audio->music_play(&s); }
// Volume 0..15 (15 = as written) and pan of music.
inline void musicMix(uint32_t volume, int32_t pan = 0) { ARCLET_MARK_USE(audio); arc_sys->audio->music_mix(volume, pan); }
// -100 left, 0 centre, 100 right: for what the game plays on the channel. One speaker ignores it.
inline void pan(uint32_t ch, int32_t pan) { ARCLET_MARK_USE(audio); arc_sys->audio->pan(ch, pan); }
// The game's own mixed sound: mono int16 samples in a queue. False without a PCM speaker.
inline bool streamOpen(int16_t *buffer, uint32_t frames, uint32_t rate) {
  ARCLET_MARK_USE(audio);
  return arc_sys->audio->stream_open(buffer, frames, rate) == 0;
}
// The same with left and right in turn: the buffer holds frames * 2 values.
inline bool streamOpenStereo(int16_t *buffer, uint32_t frames, uint32_t rate) {
  ARCLET_MARK_USE(audio);
  return arc_sys->audio->stream_open_stereo(buffer, frames, rate) == 0;
}
inline uint32_t streamWrite(const int16_t *pcm, uint32_t frames) { return arc_sys->audio->stream_write(pcm, frames); }
inline uint32_t streamSpace() { return arc_sys->audio->stream_space(); }
inline void streamClose() { arc_sys->audio->stream_close(); }
inline void rumble(uint32_t ms) { ARCLET_MARK_USE(rumble); arc_sys->input->rumble(ms); }
// saves
template <class T> bool saveRead(const char *name, T &value) {
  return arc_sys->saves->read(name, 0, &value, sizeof value) == int32_t(sizeof value);
}
template <class T> bool saveWrite(const char *name, const T &value) {
  return arc_save_write(arc_sys, name, &value, sizeof value) == 0;
}
}  // namespace arc
#endif
#endif /* ARCLET_ARCLET_H */
