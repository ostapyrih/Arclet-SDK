#include <arclet/game_ui.h>
#include <cassert>
#include "fake_sys.h"
#include <initializer_list>

using namespace arc::game_ui;

namespace {
int cam_x,cam_y,sprites,labels;
Rect clip_rect{}, fill_rect{};
int32_t face;
constexpr int32_t world_face = 7;
void screen_clip(int x,int y,int w,int h) { clip_rect={x,y,w,h}; }
void camera(int x,int y) { cam_x=x; cam_y=y; }
void paint(int x,int y,int w,int h,uint32_t) { fill_rect={x,y,w,h}; }
void font(int32_t f) { face=f; }
const ArcSprite *registered[4];
int32_t image_of(const ArcSprite *s) {
  for (int i=0;i<4;i++) { if (registered[i]==s) return i+1; if (!registered[i]) { registered[i]=s; return i+1; } }
  return ARC_GFX_EFULL;
}
int sprite_x,sprite_y,label_x,label_y;
Rect sprite_clip,label_clip;
const ArcSprite *last_sprite;
bool is_mono;
const ArcSys &api() {
  static FakeSys s;
  s.gfx.width =[] { return is_mono ? 128 : 160; };
  s.gfx.height =[] { return is_mono ? 64 : 120; };
  s.display.info=[](ArcDisplayInfo *d) { *d={}; d->panel=is_mono ? ARC_PANEL_MONO : ARC_PANEL_COLOR; };
  s.gfx.camera =camera;
  s.gfx.clip =screen_clip;
  s.text.use =font;
  s.gfx.image =image_of;
  s.text.draw =[](const char*,int x,int y,uint32_t,uint32_t) {
    ++labels; label_x=x; label_y=y; label_clip=clip_rect; return 6;
  };
  s.gfx.draw =[](int32_t image,uint32_t frame,int x,int y,uint32_t flags) {
    assert(image>0 && frame==0 && flags==0 && cam_x==0 && cam_y==0);
    last_sprite=registered[image-1]; ++sprites; sprite_x=x; sprite_y=y; sprite_clip=clip_rect;
  };
  s.gfx.fill_rect =paint;
  s.gfx.rect =paint;
  s.gfx.pixel =[](int x,int y,uint32_t) { assert(x>=0 && y>=0 && x<128 && y<64); };
  return s.sys;
}
Input edge(uint32_t k) { return {k,k,0}; }
Input repeat(uint32_t k) { return {k,0,k}; }
Input touch(int x,int y) { return {0,0,0,{int16_t(x),int16_t(y),1,1,0,0}}; }
Input hold(int x,int y) { return {0,0,0,{int16_t(x),int16_t(y),1,0,0,0}}; }
Input lift(int x,int y) { return {0,0,0,{int16_t(x),int16_t(y),0,0,1,0}}; }

void checkTouch() {
  constexpr Entry rows[]={{"A"},{"Locked",false},{"B"},{"C"},{"D",false},{"E"}};
  constexpr Rect r{10,20,100,30};  // three rows of ten
  ListState list;
  auto e=list.update(rows,6,r,10,touch(20,45));
  assert(e.action==Action::Focus && e.index==2);
  e=list.update(rows,6,r,10,lift(21,44));
  assert(e.action==Action::Activate && e.index==2);
  assert(list.update(rows,6,r,10,{}).action==Action::None);
  list.update(rows,6,r,10,touch(20,35));  // a disabled row
  assert(list.update(rows,6,r,10,lift(20,35)).action==Action::None && list.focus==2);
  // A drag scrolls by what the finger went, keeps the focus in sight and activates nothing.
  list.update(rows,6,r,10,touch(20,45));
  e=list.update(rows,6,r,10,hold(20,15));
  assert(list.top==3 && e.action==Action::Focus && e.index==3);
  assert(list.update(rows,6,r,10,lift(20,15)).action==Action::None);
  assert(list.update(rows,6,r,10,edge(ARC_BTN_B)).action==Action::Cancel);
  // A finger that came from elsewhere, or left the list, is no tap.
  list.update(rows,6,r,10,touch(20,5));
  assert(list.update(rows,6,r,10,lift(20,25)).action==Action::None);
  list.update(rows,6,r,10,touch(20,25));
  assert(list.update(rows,6,r,10,lift(200,25)).action==Action::None);
  constexpr Entry disabled[]={{"No",false}};
  ListState none;
  none.update(disabled,1,r,10,touch(20,25));
  assert(none.update(disabled,1,r,10,lift(20,25)).action==Action::None);

  InputGate gate;  // the finger that opened a screen does not press what is on it
  gate.enter(hold(1,1));
  assert(!gate.update(hold(1,1)).touch.down && !gate.update(lift(1,1)).touch.released);
  assert(gate.update(touch(1,1)).touch.pressed && gate.update(lift(1,1)).touch.released);
  gate.enter(lift(1,1));
  assert(gate.update(touch(1,1)).touch.pressed);

  Confirm modal;
  assert(modal.update(touch(100,25),r)==Action::None && modal.yes);
  assert(modal.update(lift(100,25),r)==Action::Activate);
  assert(modal.update(lift(20,25),r)==Action::Cancel && !modal.yes);
  assert(modal.update(edge(ARC_BTN_RIGHT),r)==Action::None && modal.yes);
  Toggle toggle;
  assert(!toggle.update(touch(20,25),r) && toggle.update(lift(20,25),r) && toggle.value);
  assert(!toggle.update(lift(20,25),r,false) && toggle.value);
  Steps steps{0,5};
  assert(steps.update(touch(109,25),r) && steps.value==5);
  assert(steps.update(hold(10,25),r) && steps.value==0);
  assert(!steps.update(hold(9,25),r));
  assert(lift(20,25).softkeys(r).press(ARC_BTN_A) && lift(100,25).softkeys(r).press(ARC_BTN_B));
  assert(!lift(20,25).softkeys(r).touch.released && !touch(20,25).softkeys(r).edge);
}
} // namespace

int main() {
  checkTouch();
  constexpr Entry rows[]={{"A"},{"Locked",false},{"B"},{"C"},{"D",false},{"E"}};
  ListState list;
  list.sync(rows,6,2);
  assert(list.focus==0 && list.top==0);
  auto moved=list.update(rows,6,2,edge(ARC_BTN_DOWN));
  assert(moved.action==Action::Focus && moved.index==2 && list.top==1);
  assert(list.update(rows,6,2,repeat(ARC_BTN_DOWN)).index==3 && list.top==2);
  assert(list.update(rows,6,2,repeat(ARC_BTN_DOWN)).index==5 && list.top==4);
  assert(list.update(rows,6,2,repeat(ARC_BTN_DOWN)).action==Action::None);
  assert(list.update(rows,6,2,repeat(ARC_BTN_A)).action==Action::None);
  assert(list.update(rows,6,2,edge(ARC_BTN_A|ARC_BTN_UP)).index==5);
  assert(list.update(rows,6,2,edge(ARC_BTN_A|ARC_BTN_B)).action==Action::Cancel);
  assert(list.update(rows,6,2,edge(ARC_BTN_UP|ARC_BTN_DOWN)).action==Action::None);
  constexpr Entry disabled[]={{"No",false}};
  assert(list.update(disabled,1,1,edge(ARC_BTN_A)).action==Action::None && list.focus==-1 && list.top==0);
  assert(list.update(nullptr,0,0,edge(ARC_BTN_B)).action==Action::Cancel);

  InputGate gate;
  gate.enter(edge(ARC_BTN_A|ARC_BTN_DOWN));
  assert(!gate.update(repeat(ARC_BTN_A|ARC_BTN_DOWN)).axis(ARC_BTN_UP,ARC_BTN_DOWN));
  assert(!gate.update({ARC_BTN_A,0,0}).press(ARC_BTN_A));
  gate.update({});
  assert(gate.update(edge(ARC_BTN_A)).press(ARC_BTN_A));

  Confirm modal;
  assert(modal.update(edge(ARC_BTN_A))==Action::Cancel);
  assert(modal.update(repeat(ARC_BTN_RIGHT))==Action::None && modal.yes);
  assert(modal.update(repeat(ARC_BTN_A))==Action::None);
  assert(modal.update(edge(ARC_BTN_A|ARC_BTN_B))==Action::Cancel);
  assert(modal.update(edge(ARC_BTN_A))==Action::Activate);
  modal.reset(); assert(!modal.yes);
  Toggle toggle;
  assert(!toggle.update(repeat(ARC_BTN_A)) && !toggle.value);
  assert(!toggle.update(edge(ARC_BTN_A),false) && !toggle.value);
  assert(toggle.update(edge(ARC_BTN_A)) && toggle.value);
  Steps steps{1,2};
  assert(steps.update(repeat(ARC_BTN_RIGHT)) && steps.value==2);
  assert(!steps.update(repeat(ARC_BTN_RIGHT)) && steps.value==2);
  assert(!steps.update(edge(ARC_BTN_LEFT),false) && steps.value==2);

  const ArcSys &s=api();
  const uint8_t px[]={0};
  const ArcSprite mono={8,6,4,15,1,px}, color={12,10,4,15,1,px};
  const Image image{&color,&mono};
  for (bool small_mode : {false,true}) {
    is_mono=small_mode;
    sprites=labels=0;
    {
      const Painter u(s,{}, {20,40,{7,9,98,51},world_face});
      u.image({-2,3,6,4},image);
      assert(sprites==1 && last_sprite==(is_mono ? &mono : &color));
      assert(sprite_clip.x==0 && sprite_clip.w==4 &&
             sprite_clip.y==3 && sprite_clip.h==4);
      assert(sprite_x==(is_mono ? -3 : -5) && sprite_y==(is_mono ? 2 : 0));
      u.image({500,500,10,10},image);
      u.image({1,1,0,0},image);
      assert(sprites==1);
      u.label({10,5,20,9},"MIRA",Text::Title,ARC_ALIGN_CENTER);
      assert(labels==1 && label_x==20 && label_y==5 && label_clip.w==20);
      assert(face==(is_mono ? ARC_FONT_SMALL : ARC_FONT_MAIN));
      u.fill({-1,-3,8,6},3);
      assert(fill_rect.x==0 && fill_rect.y==0 && fill_rect.w==7 && fill_rect.h==3);
      u.icon({-3,-3,8,8},Icon::Check);
    }
    assert(cam_x==20 && cam_y==40 && clip_rect.x==7 && clip_rect.w==98 && face==world_face);
  }
}
