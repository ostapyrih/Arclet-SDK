#include <arclet/arclet.h>
#include <arclet/game_ui.h>
#include <stdio.h>
#include "assets.h"

namespace {
using namespace arc::game_ui;
enum class Screen { Flight, Pause, Bag, Item, Settings, Talk, Confirm };
constexpr Theme color{1,4,7,6,10,10,0,2};
constexpr Theme mono{0,7,7,6,7,7,0,5};
constexpr uint8_t monoLevels[256]={0,0,0,4,7,8,9,16,9,10,16,13,13,8,11,0};

constexpr Entry pause_menu[]={{"Resume"},{"Inventory"},{"Settings"},{"Restart run"}};
constexpr Entry settings_menu[]={{"Sound"},{"Glow"},{"Offline sync",false}};
constexpr Entry bag_menu[]={{"Gate pass"},{"Star chart"},{"Blue crystal"},{"Locked cache",false},
                            {"Comet coin"},{"Repair kit"},{"Old key"}};
constexpr const char *descs[]={"Outer gate\npass.","Map of the\nNova sector.",
  "Rare light\nsource.","Not yet\nunlocked.","A Comet IX\nsouvenir.",
  "Repairs\nyour ship.","An unmarked\nkey."};

struct Game {
  Screen screen=Screen::Flight;
  InputGate gate;
  ListState pause, bag, settings;
  Confirm confirm;
  Toggle sound{true};
  Steps glow{3,5};
  int score=120, health=75, equipped=-1, x=67;
  bool flash=false;

  void go(Screen s, Input raw) {
    screen=s;
    gate.enter(raw);
  }

  // Where a widget is, for drawing it and for a finger on it.
  struct Layout {
    bool small;
    int w=arc::width(), h=arc::height(), title=small ? 9 : 16;
    int row=small ? 10 : 20, bag_row=small ? 12 : 14;
    Rect foot() const { return {3,h-9,w-6,8}; }
    Rect pause() const { return {7,title+6,w-14,small ? 36 : 72}; }
    Rect settings() const { return {6,title+7,small ? 62 : 82,row*3}; }
    Rect sound() const { return {small ? 78 : 103,title+7,small ? 39 : 41,row}; }
    Rect glow() const { return {small ? 78 : 103,title+7+row+2,small ? 39 : 41,row-4}; }
    Rect bag() const { return {6,title+7,small ? w-12 : 88,bag_row*(small ? 3 : 5)}; }
    Rect confirm() const { return {7,small ? 33 : 54,w-14,small ? 13 : 22}; }
  };

  void update(Input raw, bool small) {
    const Layout at{small};
    Input in=gate.update(raw).softkeys(at.foot());
    auto leave=[&](Screen target) { go(target,raw); };
    auto beep=[&] { if (sound.value) arc::note(0,ARC_WAVE_SQUARE,520,4,35); };
    switch (screen) {
      case Screen::Flight:
        x+=3*in.axis(ARC_BTN_LEFT,ARC_BTN_RIGHT);
        if (in.touch.down && in.touch.y<at.foot().y) x+=max(-3,min(3,in.touch.x-x));  // it flies to the finger
        x=max(9,min(arc::width()-12,x));
        if (in.press(ARC_BTN_B)) leave(Screen::Pause);
        else if (in.press(ARC_BTN_A)) { score+=10; beep(); leave(Screen::Talk); }
        break;
      case Screen::Pause: {
        const Event e=pause.update(pause_menu,4,at.pause(),small ? 9 : 18,in);
        if (e.action==Action::Cancel) leave(Screen::Flight);
        if (e.action==Action::Activate) {
          beep();
          if (e.index==3) confirm.reset();
          const Screen targets[]={Screen::Flight,Screen::Bag,Screen::Settings,Screen::Confirm};
          leave(targets[e.index]);
        }
        break;
      }
      case Screen::Settings: {
        const Event e=settings.update(settings_menu,3,at.settings(),at.row,in);
        if (e.action==Action::Cancel) leave(Screen::Pause);
        else if (e.action==Action::Activate && e.index==0) { sound.value=!sound.value; beep(); }
        else if (sound.update(in,at.sound())) beep();
        else if (in.on(at.glow())) { settings.focus=1; glow.update(in,at.glow()); }
        else if (e.action!=Action::Focus && settings.focus==1) glow.update(in);
        break;
      }
      case Screen::Bag: {
        auto e=bag.update(bag_menu,7,at.bag(),at.bag_row,in);
        if (e.action==Action::Cancel) leave(Screen::Pause);
        else if (e.action==Action::Activate) {
          if (small) leave(Screen::Item);
          else equipped=e.index;
          beep();
        }
        break;
      }
      case Screen::Item:
        if (in.press(ARC_BTN_B)) leave(Screen::Bag);
        else if (in.press(ARC_BTN_A)) { equipped=bag.focus; beep(); leave(Screen::Bag); }
        break;
      case Screen::Talk:
        if (in.press(ARC_BTN_B) || in.press(ARC_BTN_A)) leave(Screen::Flight);
        break;
      case Screen::Confirm: {
        const auto action=confirm.update(in,at.confirm());
        if (action==Action::Cancel) leave(Screen::Pause);
        else if (action==Action::Activate) {
          score=0; health=100; equipped=-1; flash=true; leave(Screen::Flight);
        }
        break;
      }
    }
  }

  void detail(const Painter &ui, Rect r, bool wide) const {
    const int i=bag.focus;
    if (i<0) return;
    ui.panel(r);
    const int ox=r.x+(wide ? 8 : 24);
    const int text_x=wide ? r.x+4 : r.x+47;
    const int text_y=wide ? r.y+34 : r.y+6;
    ui.image({ox,r.y+4,wide ? 39 : 18,wide ? 26 : 20},badge);
    ui.label({text_x,text_y,max(0,r.x+r.w-text_x-3),16},descs[i]);
    if (equipped==i) ui.label({text_x,text_y+18,max(0,r.x+r.w-text_x-3),7},"Equipped",Text::Body,ARC_ALIGN_LEFT,ui.theme().accent);
  }

  void draw(const Painter &u) {
    const bool small=u.mono();
    const int w=u.screen().w, h=u.screen().h;
    const auto &t=u.theme();
    const Layout at{small};
    const int title=at.title;
    const Rect foot=at.foot();
    u.fill(u.screen(),0);
    u.panel({2,2,w-4,h-4});
    const auto title_bar=[&](const char *text) {
      u.fill({3,3,w-6,title},small ? 0 : 2);
      u.label({7,small ? 4 : 7,w-14,title},text,Text::Title,ARC_ALIGN_LEFT,t.accent);
      u.fill({6,title+3,w-12,1},t.border);
    };

    if (screen==Screen::Flight) {
      title_bar("STAR COURIER");
      u.icon({5,title+7,9,9},Icon::Heart,small ? 7 : 8);
      u.meter({17,title+8,small ? 39 : 55,5},uint16_t(health),100,small ? 7 : 8);
      char buf[24];
      snprintf(buf,sizeof buf,"SCORE %d",score);
      u.label({w-59,title+8,51,8},buf,Text::Body,ARC_ALIGN_RIGHT);
      const int sky_y=title+19;
      u.image({4,sky_y,w-8,small ? 16 : 25},station_strip);
      const int y=small ? 50 : 83;
      u.fill({x-3,y+3,7,1},t.accent);
      u.fill({x-1,y,3,3},t.accent);
      u.fill({x,y+4,1,1},small ? 7 : (glow.value>2 ? 8 : 6));
      if (!small) u.label({7,92,w-14,8},flash ? "Run restarted" : "Dock 09 / Nova Station",
                           Text::Body,ARC_ALIGN_CENTER,t.muted);
      u.softkeys(foot,"A Talk","B Pause");
    } else if (screen==Screen::Pause) {
      title_bar("PAUSED");
      pause.draw(u,at.pause(),pause_menu,4,small ? 9 : 18);
      u.softkeys(foot,"A Open","B Back");
    } else if (screen==Screen::Settings) {
      title_bar("SETTINGS");
      settings.draw(u,at.settings(),settings_menu,3,at.row);
      u.toggle(at.sound(),sound.value,settings.focus==0);
      u.slider(at.glow(),glow.value,glow.maximum,settings.focus==1);
      u.softkeys(foot,settings.focus==1 ? "L/R Adjust" : "A Toggle","B Back");
    } else if (screen==Screen::Bag) {
      title_bar("INVENTORY");
      bag.draw(u,at.bag(),bag_menu,7,at.bag_row);
      if (!small) detail(u,{97,at.bag().y,w-104,70},true);
      u.softkeys(foot,small ? "A Details" : "A Equip","B Back");
    } else if (screen==Screen::Item) {
      title_bar("ITEM DETAILS");
      detail(u,{6,title+6,w-12,37},false);
      u.softkeys(foot,"A Equip","B Back");
    } else if (screen==Screen::Talk) {
      title_bar("NOVA STATION");
      const Rect pr=small ? Rect{6,17,30,29} : Rect{8,30,52,56};
      u.outline(pr,t.border);
      u.image(inset(pr,1),pilot);
      const int xx=small ? 41 : 67;
      u.label({xx,small ? 17 : 32,w-xx-7,11},"MIRA",Text::Title,ARC_ALIGN_LEFT,t.accent);
      u.label({xx,small ? 26 : 49,w-xx-6,30},small ? "Pass is ready.\nGate 09, courier!" :
              "Your pass is ready.\nGate 09 is open.\nSafe travels, courier!");
      if (!small) u.label({8,94,w-16,8},"COMMS / 01",Text::Body,ARC_ALIGN_LEFT,t.muted);
      u.softkeys(foot,"A Continue","B Back");
    } else {
      title_bar("RESTART RUN?");
      u.label({8,title+8,w-16,11},"Score and cargo reset.");
      confirm.draw(u,at.confirm(),"Cancel","Restart");
      u.softkeys(foot,"A Choose","B Cancel");
    }
  }
};
} // namespace

extern "C" int game_main(const ArcSys *sys) {
  const bool small = arc::monoPanel();
  if (arc::openCanvas() != 0) return -1;
  sys->gfx->palette(0,courier_palette_count,courier_palette);
  if (small) sys->gfx->mono_map(monoLevels);
  Game game;
  while (arc::running()) {
    arc::nextFrame();
    game.update(Input::read(*sys),small);
    { Painter ui(*sys,small ? mono : color); game.draw(ui); }
    arc::endFrame();
  }
  return 0;
}
