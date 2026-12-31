/* Game-local, opt-in UI. The system screens of Arclet OS (arc::ui) are not part of the SDK. */
#ifndef ARCLET_GAME_UI_H
#define ARCLET_GAME_UI_H
#include <arclet/system_api.h>

namespace arc::game_ui {

struct Rect { int x = 0, y = 0, w = 0, h = 0; };
constexpr int min(int a, int b) { return a < b ? a : b; }
constexpr int max(int a, int b) { return a > b ? a : b; }
constexpr bool contains(Rect r, int x, int y) {
  return x >= r.x && x < r.x+r.w && y >= r.y && y < r.y+r.h;
}
constexpr Rect intersect(Rect a, Rect b) {
  if (a.w <= 0 || a.h <= 0 || b.w <= 0 || b.h <= 0) return {};
  const int x = max(a.x,b.x), y = max(a.y,b.y);
  return {x,y, max(0,min(a.x+a.w,b.x+b.w)-x), max(0,min(a.y+a.h,b.y+b.h)-y)};
}
constexpr Rect inset(Rect r, int p) {
  return {r.x+p,r.y+p,max(0,r.w-2*p),max(0,r.h-2*p)};
}

// All values belong to the game's active palette. No library-owned palette.
struct Theme {
  uint8_t surface = 0, border = 7, fg = 7, muted = 6, accent = 7;
  uint8_t focus = 7, on_focus = 0, track = 5;
};
struct Image { const ArcSprite *color; const ArcSprite *mono; };
enum class Icon { Arrow, Check, Cross, Heart, Bag, Gear };
enum class Text { Body, Title };

// No ABI getters exist for previous graphics state: the game supplies it
// when it draws world content after the overlay. Default leaves whole canvas,
// camera zero and the main font. Construct the painter after drawing the world.
struct Restore {
  int camera_x = 0, camera_y = 0;
  Rect clip{};
  int32_t font = ARC_FONT_MAIN;
};
class Painter {
  const ArcSys &s_;
  Rect bounds_;
  Theme style_;
  Restore restore_;
  bool mono_;
  static bool empty(Rect r) { return r.w <= 0 || r.h <= 0; }
  void clip(Rect r) const { s_.gfx->clip(r.x,r.y,r.w,r.h); }
  template<class Draw> void clipped(Rect r, Draw draw) const {
    r = intersect(bounds_,r);
    if (empty(r)) return;            // Zero-sized gfx_clip would reset to full screen.
    clip(r);
    draw();
    clip(bounds_);
  }

 static bool panelMono(const ArcSys &s) {
    ArcDisplayInfo d{};
    s.display->info(&d);
    return d.panel == ARC_PANEL_MONO;
  }

 public:
  explicit Painter(const ArcSys &s, Theme theme = {}, Restore restore = {})
      : s_(s), bounds_{0,0,s.gfx->width(),s.gfx->height()}, style_(theme),
        restore_(restore), mono_(panelMono(s)) {
    s_.gfx->camera(0,0);
    clip(bounds_);
    s_.text->use(ARC_FONT_SMALL);
  }
  Painter(const Painter &) = delete;
  Painter &operator=(const Painter &) = delete;
  ~Painter() {
    s_.gfx->camera(restore_.camera_x,restore_.camera_y);
    clip(restore_.clip);
    s_.text->use(restore_.font);
  }
  Rect screen() const { return bounds_; }
  bool mono() const { return mono_; }
  const Theme &theme() const { return style_; }
  void fill(Rect r, uint8_t color) const {
    r = intersect(bounds_,r);
    if (!empty(r)) s_.gfx->fill_rect(r.x,r.y,r.w,r.h,color);
  }
  void outline(Rect r, uint8_t color) const {
    if (!empty(intersect(bounds_,r))) s_.gfx->rect(r.x,r.y,r.w,r.h,color);
  }
  void panel(Rect r, bool edge = true) const {
    fill(r,style_.surface);
    if (edge) outline(r,style_.border);
  }
  void label(Rect r, const char *text, Text size = Text::Body,
             uint32_t align = ARC_ALIGN_LEFT, int color = -1) const {
    if (!text || !*text) return;
    clipped(r,[&] {
      const bool large = size == Text::Title && !mono_;
      s_.text->use(large ? ARC_FONT_MAIN : ARC_FONT_SMALL);
      // text_draw aligns around x; in this API it is not a bounding-box origin.
      const int x = align == ARC_ALIGN_CENTER ? r.x+r.w/2 :
                    align == ARC_ALIGN_RIGHT ? r.x+r.w : r.x;
      s_.text->draw(text,x,r.y,color < 0 ? style_.fg : uint32_t(color),align);
    });
  }
  void image(Rect r, const Image &asset) const {
    const ArcSprite *sprite = mono_ ? asset.mono : asset.color;
    if (!sprite || !sprite->w || !sprite->h) return;
    clipped(r,[&] {
      const int x = r.x+(r.w-int(sprite->w))/2, y = r.y+(r.h-int(sprite->h))/2;
      s_.gfx->draw(s_.gfx->image(sprite),0,x,y,0);
    });
  }
  void icon(Rect r, Icon icon, int color = -1) const {
    // Fixed 7x7 icons. Smaller boxes clip; larger ones centre without resampling.
    static constexpr uint8_t masks[][7] = {
      {0,8,12,126,12,8,0}, {0,1,2,68,40,16,0}, {65,34,20,8,20,34,65},
      {0,54,127,127,62,28,8}, {28,34,127,65,65,65,127}, {8,42,28,99,28,42,8},
    };
    const unsigned id = unsigned(icon);
    if (id >= sizeof masks/sizeof *masks) return;
    const Rect cl = intersect(bounds_,r);
    if (empty(cl)) return;
    const int ox=r.x+(r.w-7)/2, oy=r.y+(r.h-7)/2;
    for (int y=0;y<7;y++) for (int x=0;x<7;x++) {
      const int px=ox+x, py=oy+y;
      if ((masks[id][y] & (1u<<(6-x))) && px>=cl.x && px<cl.x+cl.w && py>=cl.y && py<cl.y+cl.h)
        s_.gfx->pixel(px,py,color < 0 ? style_.accent : uint32_t(color));
    }
  }
  void button(Rect r, const char *text, bool focused = false, bool enabled = true) const {
    const bool hot = focused && enabled;
    fill(r,hot ? style_.focus : style_.surface);
    if (hot) outline(r,style_.accent);
    label({r.x+3,r.y+max(0,(r.h-6)/2),max(0,r.w-6),min(r.h,7)},text,Text::Body,
          ARC_ALIGN_LEFT,hot ? style_.on_focus : (enabled ? style_.fg : style_.muted));
  }
  void toggle(Rect r, bool on, bool focused = false, bool enabled = true) const {
    button(r,on ? "ON" : "OFF",focused,enabled);
  }
  void meter(Rect r, uint16_t value, uint16_t maximum, int color = -1) const {
    fill(r,style_.track);
    outline(r,style_.border);
    Rect bar = inset(r,1);
    bar.w = maximum ? int(uint32_t(max(0,min(bar.w,65535)))*min(value,maximum)/maximum) : 0;
    fill(bar,color < 0 ? style_.accent : uint8_t(color));
  }
  void slider(Rect r, uint16_t step, uint16_t max_step, bool focused = false) const {
    meter(r,step,max_step,focused ? style_.focus : style_.accent);
    if (r.w > 2 && r.h > 2 && max_step) {
      const int x = r.x+1+int(uint32_t(min(r.w-3,65535))*min(step,max_step)/max_step);
      fill({x,r.y+1,1,r.h-2},focused ? style_.on_focus : style_.fg);
    }
  }
  void softkeys(Rect r, const char *left, const char *right) const {
    fill(r,style_.surface);
    const int split=r.w/2;
    label({r.x+2,r.y+1,max(0,split-3),max(0,r.h-1)},left);
    label({r.x+split,r.y+1,max(0,r.w-split-2),max(0,r.h-1)},right,Text::Body,ARC_ALIGN_RIGHT);
  }
};

struct Input {
  uint32_t down = 0, edge = 0, repeated = 0;
  ArcPointer touch{};  // a finger on the touch panel; all zero without one
  static Input read(const ArcSys &s) {
    Input in{s.input->held(),s.input->pressed(),s.input->repeat()};
    s.input->pointer(&in.touch);
    return in;
  }
  bool press(uint32_t mask) const { return (edge & mask) != 0; }
  int axis(uint32_t neg, uint32_t pos) const {
    const uint32_t motion = edge | repeated;
    return int(bool(motion & pos)) - int(bool(motion & neg));
  }
  // The finger is on r, or was lifted there in this frame (tap).
  bool on(Rect r) const { return (touch.down || touch.released) && contains(r,touch.x,touch.y); }
  bool tap(Rect r) const { return touch.released && contains(r,touch.x,touch.y); }
  // The same input with a tap on either half of Painter::softkeys as its button.
  Input softkeys(Rect r, uint32_t left = ARC_BTN_A, uint32_t right = ARC_BTN_B) const {
    Input in=*this;
    if (tap(r)) { in.edge|=touch.x < r.x+r.w/2 ? left : right; in.touch={}; }
    return in;
  }
};

// Call enter() when switching screens to suppress the held opening button
// (including repeats) and the finger up to release. This does not consume or intercept HOME.
struct InputGate {
  uint32_t blocked = 0;
  bool finger = false;
  void enter(Input current) { blocked = current.down | current.edge; finger = current.touch.down; }
  Input update(Input in) {
    blocked &= in.down | in.edge;
    if (in.touch.pressed) finger = false;
    const ArcPointer touch = finger ? ArcPointer{} : in.touch;
    finger = finger && in.touch.down;
    return {in.down & ~blocked,in.edge & ~blocked,in.repeated & ~blocked,touch};
  }
};

struct Entry { const char *label; bool enabled = true; };
enum class Action { None, Focus, Activate, Cancel };
struct Event { Action action = Action::None; int index = -1; };

struct ListState {
  int focus = -1, top = 0;
  // The finger on the list: where the drag has got to, and whether it is one.
  int from = 0;
  bool held = false, dragged = false;

  void sync(const Entry *rows, int count, int visible) {
    if (!rows || count <= 0) { focus=-1; top=0; return; }
    visible=max(1,visible);
    if (focus < 0 || focus >= count || !rows[focus].enabled) {
      focus=-1;
      for (int i=0;i<count;i++) if (rows[i].enabled) { focus=i; break; }
    }
    top=focus<0 ? 0 : max(0,min(top,count-visible));
    if (focus >= 0) {
      if (focus < top) top=focus;
      if (focus-top >= visible) top=focus-visible+1;
    }
  }

  Event update(const Entry *rows, int count, int visible, Input in) {
    sync(rows,count,visible);
    if (in.press(ARC_BTN_B)) return {Action::Cancel,focus};
    if (focus < 0) return {};
    if (in.press(ARC_BTN_A)) return {Action::Activate,focus};
    const int d=in.axis(ARC_BTN_UP,ARC_BTN_DOWN);
    if (d) {
      for (int i=focus+d;i>=0 && i<count;i+=d) if (rows[i].enabled) {
        focus=i; sync(rows,count,visible); return {Action::Focus,focus};
      }
    }
    return {};
  }

  // The same for a list drawn in r: a finger focuses a row, a tap activates it, a drag
  // scrolls. Take the rectangle and the row height that draw() gets.
  Event update(const Entry *rows, int count, Rect r, int row_h, Input in) {
    const int visible=row_h > 0 ? max(1,r.h/row_h) : 1;
    const Event e=update(rows,count,visible,in);
    const ArcPointer &t=in.touch;
    if (t.pressed) { held=contains(r,t.x,t.y); dragged=false; from=t.y; }
    if (!held || row_h <= 0 || focus < 0 || e.action == Action::Activate || e.action == Action::Cancel) {
      held=held && t.down;
      return e;
    }
    held=t.down;
    const int was=focus, slop=max(4,row_h/2);
    if (t.y-from > slop || from-t.y > slop) dragged=true;
    if (dragged) {
      const int steps=(from-t.y)/row_h, last=max(0,count-visible);
      from-=steps*row_h;
      top=max(0,min(last,top+steps));
      // The focus stays in sight, on the nearest row that takes it.
      const int near=max(top,min(top+visible-1,focus));
      for (int d=0;d<visible;d++) {
        const int a=near-d, b=near+d;
        if (a >= top && a < count && rows[a].enabled) { focus=a; break; }
        if (b < min(count,top+visible) && rows[b].enabled) { focus=b; break; }
      }
      sync(rows,count,visible);
    } else {
      const int i=t.y >= r.y ? top+(t.y-r.y)/row_h : -1;
      if (contains(r,t.x,t.y) && i < min(count,top+visible) && rows[i].enabled) {
        focus=i;
        if (t.released) return {Action::Activate,focus};
      }
    }
    return focus != was ? Event{Action::Focus,focus} : e;
  }

  void draw(const Painter &ui, Rect r, const Entry *rows, int count, int row_h) const {
    if (!rows || row_h <= 0 || r.w <= 0 || r.h < row_h || count <= 0) return;
    const int first=max(0,min(top,count-1));
    const int n=min(r.h/row_h,count-first);
    for (int i=0;i<n;i++) {
      const Entry &row=rows[first+i];
      ui.button({r.x,r.y+i*row_h,max(0,r.w-3),row_h},row.label,focus==first+i,row.enabled);
    }
    if (first > 0 || first+n < count) {
      const int thumb=min(r.h,max(2,int(uint32_t(r.h)*uint32_t(n)/uint32_t(count))));
      const int y=r.y+int(uint32_t(r.h-thumb)*uint32_t(first)/uint32_t(max(1,count-n)));
      ui.fill({r.x+r.w-2,r.y,1,r.h},ui.theme().track);
      ui.fill({r.x+r.w-2,y,1,thumb},ui.theme().accent);
    }
  }
};

struct Toggle {
  bool value = false;
  bool update(Input in, bool enabled = true) {
    if (!enabled || in.press(ARC_BTN_B) || !in.press(ARC_BTN_A)) return false;
    value=!value;
    return true;
  }
  // Drawn in r by Painter::toggle: a tap there turns it, wherever the focus is.
  bool update(Input in, Rect r, bool enabled = true) {
    if (!in.tap(r)) return false;
    if (enabled) value=!value;
    return enabled;
  }
};
struct Steps {
  uint16_t value = 0, maximum = 0;
  bool update(Input in, bool enabled = true) {
    if (!enabled || in.press(ARC_BTN_B)) return false;
    const int old=min(value,maximum);
    value=uint16_t(max(0,min(maximum,old+in.axis(ARC_BTN_LEFT,ARC_BTN_RIGHT))));
    return old!=value;
  }
  // Drawn in r by Painter::slider: it follows the finger.
  bool update(Input in, Rect r, bool enabled = true) {
    if (!enabled || r.w < 2 || !in.on(r)) return false;
    const int old=min(value,maximum);
    value=uint16_t((uint32_t(in.touch.x-r.x)*maximum+uint32_t(r.w-1)/2)/uint32_t(r.w-1));
    return old!=value;
  }
};
struct Confirm {
  // No action is taken by construction, by a repeat of A, or by simultaneous A+B.
  bool yes = false;
  void reset() { yes=false; }
  Action update(Input in) {
    if (in.press(ARC_BTN_B)) return Action::Cancel;
    if (in.press(ARC_BTN_A)) return yes ? Action::Activate : Action::Cancel;
    const int d=in.axis(ARC_BTN_LEFT,ARC_BTN_RIGHT);
    if (d) yes=d>0;
    return Action::None;
  }
  // The same for buttons drawn in r: a finger chooses, a tap answers.
  Action update(Input in, Rect r) {
    if (!in.on(r)) return update(in);
    yes=in.touch.x >= r.x+max(0,(r.w-2)/2)+1;
    return !in.touch.released ? Action::None : yes ? Action::Activate : Action::Cancel;
  }
  void draw(const Painter &ui, Rect r, const char *no = "Cancel", const char *ok = "Confirm") const {
    const int w=max(0,(r.w-2)/2);
    ui.button({r.x,r.y,w,r.h},no,!yes);
    ui.button({r.x+w+2,r.y,max(0,r.w-w-2),r.h},ok,yes);
  }
};

} // namespace arc::game_ui
#endif
