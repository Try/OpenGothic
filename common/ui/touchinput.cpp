#include "touchinput.h"

#include <Tempest/Application>
#include <Tempest/Painter>
#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "game/playercontrol.h"
#include "ui/dialogmenu.h"
#include "ui/documentmenu.h"
#include "ui/inventorymenu.h"
#include "ui/menuroot.h"
#include "ui/videowidget.h"
#include "utils/fileutil.h"
#include "utils/gthfont.h"
#include "world/objects/item.h"
#include "world/objects/npc.h"
#include "world/world.h"
#include "camera.h"
#include "gothic.h"
#include "resources.h"

using namespace Tempest;

static void drawPolygon(Painter& p, const Point& center, float scale, std::initializer_list<PointF> points) {
  const auto  at = points.begin();
  const float cx = float(center.x);
  const float cy = float(center.y);
  for(size_t i=2; i<points.size(); ++i) {
    p.drawTriangle(cx+at[0].x  *scale, cy+at[0].y  *scale, 0.f,0.f,
                   cx+at[i-1].x*scale, cy+at[i-1].y*scale, 0.f,0.f,
                   cx+at[i].x  *scale, cy+at[i].y  *scale, 0.f,0.f);
    }
  }

static void drawCircle(Painter& p, const Point& center, float radius) {
  const int   count = 32;
  const float step  = float(2.0*M_PI)/float(count);
  const float cx    = float(center.x);
  const float cy    = float(center.y);
  for(int i=0; i<count; ++i) {
    const float a = float(i)*step;
    const float b = float(i+1)*step;
    p.drawTriangle(cx,                    cy,                    0.f,0.f,
                   cx+std::cos(a)*radius, cy+std::sin(a)*radius, 0.f,0.f,
                   cx+std::cos(b)*radius, cy+std::sin(b)*radius, 0.f,0.f);
    }
  }

template<class T>
static void sendKey(T& widget, Event::KeyType key) {
  KeyEvent e(key);
  widget.keyDownEvent(e);
  }

static bool isMelee(WeaponState ws) {
  return ws==WeaponState::Fist || ws==WeaponState::W1H || ws==WeaponState::W2H;
  }

static bool hasQuickSave() {
  return FileUtil::exists(u"save_slot_0.sav");
  }

static WeaponState weaponState() {
  const auto pl = Gothic::inst().player();
  return pl!=nullptr ? pl->weaponState() : WeaponState::NoWeapon;
  }

TouchInput::TouchInput(PlayerControl& ctrl, DialogMenu& dialogs, InventoryMenu& inventory, DocumentMenu& document,
                       MenuRoot& rootMenu, VideoWidget& video)
  : ctrl(ctrl), dialogs(dialogs), inventory(inventory), document(document), rootMenu(rootMenu), video(video) {
  }

TouchInput::Mode TouchInput::mode() const {
  if(confirmLoad)
    return Mode::ConfirmLoad;
  if(video.isActive())
    return Mode::Video;
  if(rootMenu.isActive())
    return Mode::Menu;
  const auto world = Gothic::inst().world();
  if(world==nullptr || world->player()==nullptr || Gothic::inst().isPause())
    return Mode::None;
  if(inventory.isActive() && inventory.isOpen()!=InventoryMenu::State::LockPicking)
    return Mode::Inventory;
  if(document.isActive())
    return Mode::Document;
  if(dialogs.isActive())
    return Mode::Dialog;
  return world->isCutsceneLock() ? Mode::None : Mode::Game;
  }

bool TouchInput::isVisible(Control c, Mode m) const {
  const auto ws = weaponState();
  switch(c) {
    case Control::QuickLoad:
      return (m==Mode::Game || m==Mode::Menu) && hasQuickSave();
    case Control::Jump:
    case Control::Weapon:
    case Control::Menu:
    case Control::Inventory:
    case Control::QuickSave:
      return m==Mode::Game;
    case Control::Sneak:
      return m==Mode::Game && ws==WeaponState::NoWeapon;
    case Control::SwingL:
    case Control::SwingR:
      return m==Mode::Game && ws!=WeaponState::NoWeapon && ws!=WeaponState::Fist;
    case Control::Parade:
      return m==Mode::Game && isMelee(ws);
    case Control::Close:
      return m==Mode::Inventory || m==Mode::Document || (m==Mode::Menu && Gothic::inst().isInGame());
    case Control::Skip:
      return m==Mode::Dialog && !dialogs.isChoiceMenuActive() && dialogs.hasPhrase();
    case Control::Up:
    case Control::Down:
    case Control::Select:
      return m==Mode::Menu || (m==Mode::Dialog && dialogs.isChoiceMenuActive());
    case Control::None:
    case Control::Action:
    case Control::Stick:
    case Control::Look:
    case Control::Last:
      break;
    }
  return false;
  }

TouchInput::Control TouchInput::controlAt(const Point& pos, Mode m) const {
  for(uint8_t i=0; i<uint8_t(Control::Last); ++i) {
    const auto c = Control(i);
    if(isVisible(c,m) && controlRect(c).contains(pos))
      return c;
    }
  if(m!=Mode::Game)
    return Control::None;
  return pos.x<w()*2/5 ? Control::Stick : Control::Look;
  }

Rect TouchInput::controlRect(Control c) const {
  const float scale  = Gothic::interfaceScale(this);
  const int   size   = int(72*scale);
  const int   small  = int(52*scale);
  const int   padd   = int(12*scale);
  const int   top    = std::max(padd,margins().top);
  const int   right  = w()-std::max(padd,margins().right);
  const int   bottom = h()-std::max(padd,margins().bottom)-int(32*scale);

  const auto cell = [&](int column, int row) {
    return Rect(right-size-column*(size+padd), bottom-size-row*(size+padd), size, size);
    };

  switch(c) {
    case Control::Skip:
    case Control::Down:
      return cell(0,0);
    case Control::Jump:
    case Control::Select:
      return cell(1,0);
    case Control::Sneak:
      return cell(2,0);
    case Control::SwingR:
    case Control::Up:
      return cell(0,1);
    case Control::Parade:
      return cell(1,1);
    case Control::SwingL:
      return cell(2,1);
    case Control::Weapon:
      return cell(0,2);
    case Control::Menu:
      return Rect(right-small,top,small,small);
    case Control::Inventory:
      return Rect(right-2*small-padd,top,small,small);
    case Control::QuickSave:
      return Rect(right-3*small-2*padd,top,small,small);
    case Control::QuickLoad:
      return Rect(right-4*small-3*padd,top,small,small);
    case Control::Close:
      return Rect(inventory.isActive() ? (w()-small)/2 : right-small,top,small,small);
    case Control::None:
    case Control::Action:
    case Control::Stick:
    case Control::Look:
    case Control::Last:
      break;
    }
  return Rect();
  }

int TouchInput::stickRadius() const {
  return std::max(1,int(70*Gothic::interfaceScale(this)));
  }

Point TouchInput::stickCenter() const {
  const float scale = Gothic::interfaceScale(this);
  const int   padd  = int(24*scale);
  const int   r     = stickRadius();
  return Point(std::max(padd,margins().left)+r,h()-std::max(padd,margins().bottom)-int(32*scale)-r);
  }

PointF TouchInput::stickOffset() const {
  for(auto& t:touches) {
    if(t.control!=Control::Stick || t.released)
      continue;
    const auto  d = t.pos-t.origin;
    const float r = float(stickRadius());
    return PointF(float(d.x)/r,float(d.y)/r);
    }
  return PointF();
  }

bool TouchInput::isStickTurning() const {
  // Picking locks and leaving objects needs the direction keys
  const auto pl = Gothic::inst().player();
  return pl!=nullptr && pl->interactive()==nullptr;
  }

KeyCodec::Action TouchInput::stickDirection() const {
  const auto  d    = stickOffset();
  const float ax   = std::abs(d.x);
  const float ay   = std::abs(d.y);
  const float dead = 0.3f;
  if(ax*ax+ay*ay<dead*dead)
    return KeyCodec::Idle;
  if(isStickTurning()) {
    // Forward and back tilt a diving player instead of moving
    if(Gothic::inst().player()->isDive() && ay<ax*0.5f)
      return KeyCodec::Idle;
    const float slope = move==KeyCodec::Back ? 0.4f : 0.7f;
    return d.y>ax*slope ? KeyCodec::Back : KeyCodec::Forward;
    }
  if(ax>ay*1.5f)
    return d.x<0 ? KeyCodec::Left : KeyCodec::Right;
  return d.y<0 ? KeyCodec::Forward : KeyCodec::Back;
  }

void TouchInput::turn(uint64_t dt) {
  const auto  pl   = Gothic::inst().player();
  const float x    = stickOffset().x;
  const float dead = 0.2f;
  if(std::abs(x)<=dead || pl==nullptr || !pl->isAiQueueEmpty())
    return;
  const float k     = std::min(1.f,(std::abs(x)-dead)/(1.f-dead));
  const float speed = 160.f*k*k;
  ctrl.onRotateMouse((x>0 ? -speed : speed)*float(dt)/1000.f,0.f);
  }

void TouchInput::setMove(KeyCodec::Action next) {
  if(next!=move) {
    if(move!=KeyCodec::Idle)
      ctrl.onKeyReleased(move,KeyCodec::Mapping::Primary);
    move = next;
    if(move!=KeyCodec::Idle)
      ctrl.onKeyPressed(move,Event::K_NoKey,KeyCodec::Mapping::Primary);
    return;
    }
  // Attacks reset the movement, but a stick that is still held has no key repeat to restore it
  if(move!=KeyCodec::Idle && ctrl.isPressed(move))
    ctrl.onKeyPressed(move,Event::K_NoKey,KeyCodec::Mapping::Primary);
  }

void TouchInput::tick(uint64_t dt) {
  const auto m   = mode();
  const auto now = Application::tickCount();

  if(m!=Mode::Game)
    weaponMenu = false;
  if(const auto camera = Gothic::inst().camera())
    camera->setElevationLock(true);

  // Release only after one game tick, otherwise short taps are lost at low frame rates
  for(size_t i=0; i<touches.size();) {
    auto& t = touches[i];
    if(t.released && t.ticked) {
      const Touch touch = t;
      touches.erase(touches.begin()+std::ptrdiff_t(i));
      onReleased(touch);
      continue;
      }
    if(t.control==Control::Weapon && !t.released && m==Mode::Game && now-t.time>=400)
      weaponMenu = !weaponChoices().empty();
    if(t.control==Control::Look && !t.moved && !t.released && m==Mode::Game && now-t.time>=200) {
      const auto ws = weaponState();
      if(ws==WeaponState::Bow || ws==WeaponState::CBow || ws==WeaponState::Mage) {
        t.control = Control::Action;
        onPressed(t.control);
        }
      }
    t.ticked = true;
    ++i;
    }

  setMove(m==Mode::Game ? stickDirection() : KeyCodec::Idle);
  if(m==Mode::Game && isStickTurning())
    turn(dt);
  }

KeyCodec::Action TouchInput::keyAction(Control c) {
  switch(c) {
    case Control::Action: return KeyCodec::ActionGeneric;
    case Control::Jump:   return KeyCodec::Jump;
    case Control::Sneak:  return KeyCodec::Sneak;
    case Control::SwingL: return KeyCodec::ActionLeft;
    case Control::SwingR: return KeyCodec::ActionRight;
    case Control::Parade: return KeyCodec::Parade;
    default:              return KeyCodec::Idle;
    }
  }

void TouchInput::sendMenuKey(Event::KeyType key) {
  if(rootMenu.isActive())
    sendKey(rootMenu,key); else
    sendKey(dialogs,key);
  }

void TouchInput::onPressed(Control c) {
  const auto key = keyAction(c);
  if(key!=KeyCodec::Idle) {
    ctrl.onKeyPressed(key,Event::K_NoKey,KeyCodec::Mapping::Primary);
    return;
    }

  switch(c) {
    case Control::Menu:
      onMenu(KeyCodec::Escape);
      break;
    case Control::Inventory:
      onMenu(KeyCodec::Inventory);
      break;
    case Control::QuickSave:
      if(Gothic::inst().isInGameAndAlive())
        Gothic::inst().quickSave();
      break;
    case Control::QuickLoad:
      openConfirm();
      break;
    case Control::Close:
      if(inventory.isActive())
        sendKey(inventory,Event::K_ESCAPE);
      else if(rootMenu.isActive())
        sendKey(rootMenu,Event::K_ESCAPE);
      else
        sendKey(document,Event::K_ESCAPE);
      break;
    case Control::Skip:
      sendKey(dialogs,Event::K_ESCAPE);
      break;
    case Control::Up:
      sendMenuKey(Event::K_Up);
      break;
    case Control::Down:
      sendMenuKey(Event::K_Down);
      break;
    case Control::Select:
      sendMenuKey(Event::K_Return);
      break;
    default:
      break;
    }
  }

void TouchInput::onReleased(const Touch& t) {
  const auto key = keyAction(t.control);
  if(key!=KeyCodec::Idle)
    ctrl.onKeyReleased(key,KeyCodec::Mapping::Primary);

  if(t.control!=Control::Weapon || mode()!=Mode::Game)
    return;
  if(!weaponMenu)
    selectWeapon(KeyCodec::Weapon);
  else if(const auto a = weaponAt(t.pos); a!=KeyCodec::Idle)
    selectWeapon(a);
  }

void TouchInput::selectWeapon(KeyCodec::Action a) {
  weaponMenu = false;
  ctrl.onKeyPressed (a,Event::K_NoKey,KeyCodec::Mapping::Primary);
  ctrl.onKeyReleased(a,KeyCodec::Mapping::Primary);
  }

std::vector<TouchInput::WeaponChoice> TouchInput::weaponChoices() const {
  std::vector<WeaponChoice> ret;
  const auto pl = Gothic::inst().player();
  if(pl==nullptr)
    return ret;

  if(const auto it = pl->currentMeleeWeapon())
    ret.push_back({KeyCodec::WeaponMele,it->description()});
  if(const auto it = pl->currentRangedWeapon())
    ret.push_back({KeyCodec::WeaponBow,it->description()});
  for(uint8_t i=0; i<8; ++i) {
    if(const auto it = pl->inventory().currentSpell(i))
      ret.push_back({KeyCodec::Action(KeyCodec::WeaponMage3+i),it->description()});
    }
  return ret;
  }

Rect TouchInput::weaponChoiceRect(size_t id, const std::vector<WeaponChoice>& choices) const {
  const float scale  = Gothic::interfaceScale(this);
  const auto& fnt    = Resources::font(scale);
  const int   padd   = int(12*scale);
  const int   rowH   = int(44*scale);
  const auto  button = controlRect(Control::Weapon);

  int width = int(160*scale);
  for(auto& i:choices)
    width = std::max(width,fnt.textSize(i.name).w+2*padd);

  const int x = button.x-padd-width;
  const int y = std::max(std::max(padd,margins().top),button.y+button.h-rowH*int(choices.size()));
  return Rect(x,y+rowH*int(id),width,rowH);
  }

KeyCodec::Action TouchInput::weaponAt(const Point& pos) const {
  const auto choices = weaponChoices();
  for(size_t i=0; i<choices.size(); ++i) {
    if(weaponChoiceRect(i,choices).contains(pos))
      return choices[i].action;
    }
  return KeyCodec::Idle;
  }

void TouchInput::mouseDownEvent(MouseEvent& e) {
  const auto m = mode();
  if(m==Mode::ConfirmLoad) {
    if(confirmButton(true).contains(e.pos())) {
      closeConfirm();
      Gothic::inst().quickLoad();
      rootMenu.closeAll();
      }
    else if(confirmButton(false).contains(e.pos())) {
      closeConfirm();
      }
    return;
    }

  Touch      t;
  t.id     = e.mouseID;
  t.origin = e.pos();
  t.pos    = e.pos();
  t.time   = Application::tickCount();

  if(weaponMenu && m==Mode::Game) {
    if(const auto a = weaponAt(e.pos()); a!=KeyCodec::Idle)
      selectWeapon(a);
    weaponMenu = false;
    return;
    }

  t.control = controlAt(e.pos(),m);
  if(t.control==Control::None) {
    if(m==Mode::Dialog || m==Mode::Inventory || m==Mode::Menu || m==Mode::Video)
      e.ignore();
    return;
    }
  touches.push_back(t);
  onPressed(t.control);
  }

void TouchInput::mouseDragEvent(MouseEvent& e) {
  for(auto& t:touches) {
    if(t.id!=e.mouseID)
      continue;
    const auto dp = e.pos()-t.pos;
    t.pos = e.pos();
    const auto offset = t.pos-t.origin;
    t.moved |= std::max(std::abs(offset.x),std::abs(offset.y))>int(10*Gothic::interfaceScale(this));
    if(t.control==Control::Look && mode()==Mode::Game) {
      const float k = 1.5f;
      lookRest += PointF(float(dp.x)*k,float(dp.y)*k);
      const auto  d = Point(int(lookRest.x),int(lookRest.y));
      lookRest -= PointF(float(d.x),float(d.y));
      onLook(d);
      }
    if(t.control==Control::Stick) {
      const auto  d   = t.pos-t.origin;
      const float len = std::sqrt(float(d.x)*float(d.x)+float(d.y)*float(d.y));
      const float k   = 1.f-float(stickRadius())/std::max(len,1.f);
      if(k>0.f)
        t.origin += Point(int(float(d.x)*k),int(float(d.y)*k));
      }
    return;
    }
  }

void TouchInput::mouseUpEvent(MouseEvent& e) {
  for(auto& t:touches) {
    if(t.id!=e.mouseID)
      continue;
    t.id       = -1;
    t.pos      = e.pos();
    t.released = true;
    if(t.control==Control::Look && !t.moved && mode()==Mode::Game && Application::tickCount()-t.time<300) {
      t.control = Control::Action;
      t.ticked  = false;
      onPressed(t.control);
      }
    return;
    }
  }

void TouchInput::paintEvent(PaintEvent& e) {
  const auto m = mode();
  if(m==Mode::None)
    return;

  Painter p(e);
  if(m==Mode::ConfirmLoad) {
    paintConfirm(p);
    return;
    }
  if(m==Mode::Game)
    paintStick(p);
  for(uint8_t i=0; i<uint8_t(Control::Last); ++i) {
    if(isVisible(Control(i),m))
      paintControl(p,Control(i));
    }
  if(weaponMenu && m==Mode::Game)
    paintWeaponMenu(p);
  }

void TouchInput::paintStick(Painter& p) const {
  const int radius = stickRadius();
  Point     center = stickCenter();
  Point     knob   = center;
  for(auto& t:touches) {
    if(t.control!=Control::Stick || t.released)
      continue;
    center = t.origin;
    knob   = t.pos;
    break;
    }

  p.setBrush(Color(0,0,0, 0.3f));
  drawCircle(p,center,float(radius));
  p.setBrush(Color(1,1,1, 0.4f));
  drawCircle(p,knob,float(radius)*0.4f);
  }

void TouchInput::paintControl(Painter& p, Control c) const {
  const Rect  r       = controlRect(c);
  const Point center  = Point(r.x+r.w/2,r.y+r.h/2);
  const float s       = float(r.w)*0.25f;
  const bool  armed   = weaponState()!=WeaponState::NoWeapon && c==Control::Weapon;
  const bool  pressed = std::any_of(touches.begin(),touches.end(),[c](const Touch& t) { return t.control==c; });

  p.setBrush(Color(armed ? 0.5f : 0.f,0,0, pressed ? 0.7f : 0.4f));
  drawCircle(p,center,float(r.w)*0.5f);

  p.setBrush(Color(1,1,1, 0.8f));
  switch(c) {
    case Control::Jump:
      drawPolygon(p,center,s,{{-1.f,0.2f},{0.f,-0.8f},{1.f,0.2f}});
      drawPolygon(p,center,s,{{-1.f,0.5f},{1.f,0.5f},{1.f,0.8f},{-1.f,0.8f}});
      break;
    case Control::Sneak:
      drawPolygon(p,center,s,{{-1.f,-0.2f},{1.f,-0.2f},{0.f,0.8f}});
      drawPolygon(p,center,s,{{-1.f,-0.8f},{1.f,-0.8f},{1.f,-0.5f},{-1.f,-0.5f}});
      break;
    case Control::Weapon:
      drawPolygon(p,center,s,{{1.1f,-1.1f},{1.f,-0.7f},{-0.4f,0.7f},{-0.7f,0.4f},{0.7f,-1.f}});
      drawPolygon(p,center,s,{{-0.9f,0.f},{-0.7f,-0.2f},{0.2f,0.7f},{0.f,0.9f}});
      drawPolygon(p,center,s,{{-0.6f,0.4f},{-0.4f,0.6f},{-0.9f,1.1f},{-1.1f,0.9f}});
      break;
    case Control::SwingL:
      drawPolygon(p,center,s,{{0.6f,-0.9f},{0.6f,0.9f},{-0.9f,0.f}});
      break;
    case Control::SwingR:
      drawPolygon(p,center,s,{{-0.6f,-0.9f},{0.9f,0.f},{-0.6f,0.9f}});
      break;
    case Control::Parade:
      drawPolygon(p,center,s,{{-0.8f,-0.9f},{0.8f,-0.9f},{0.8f,0.2f},{0.f,1.1f},{-0.8f,0.2f}});
      break;
    case Control::Menu:
      for(int i=-1; i<=1; ++i) {
        const float y = float(i)*0.7f;
        drawPolygon(p,center,s,{{-1.f,y-0.15f},{1.f,y-0.15f},{1.f,y+0.15f},{-1.f,y+0.15f}});
        }
      break;
    case Control::Inventory:
      drawPolygon(p,center,s,{{-0.7f,-0.3f},{0.7f,-0.3f},{1.f,1.f},{-1.f,1.f}});
      drawPolygon(p,center,s,{{-0.5f,-0.9f},{0.5f,-0.9f},{0.5f,-0.7f},{-0.5f,-0.7f}});
      drawPolygon(p,center,s,{{-0.5f,-0.7f},{-0.3f,-0.7f},{-0.3f,-0.3f},{-0.5f,-0.3f}});
      drawPolygon(p,center,s,{{0.3f,-0.7f},{0.5f,-0.7f},{0.5f,-0.3f},{0.3f,-0.3f}});
      break;
    case Control::QuickSave:
      drawPolygon(p,center,s,{{-0.9f,-0.9f},{0.5f,-0.9f},{0.9f,-0.5f},{0.9f,0.9f},{-0.9f,0.9f}});
      p.setBrush(Color(0,0,0, 0.8f));
      drawPolygon(p,center,s,{{-0.5f,-0.9f},{0.3f,-0.9f},{0.3f,-0.3f},{-0.5f,-0.3f}});
      drawPolygon(p,center,s,{{-0.6f,0.1f},{0.6f,0.1f},{0.6f,0.7f},{-0.6f,0.7f}});
      break;
    case Control::QuickLoad:
      drawPolygon(p,center,s,{{-0.9f,-0.9f},{0.5f,-0.9f},{0.9f,-0.5f},{0.9f,0.9f},{-0.9f,0.9f}});
      p.setBrush(Color(0,0,0, 0.8f));
      drawPolygon(p,center,s,{{-0.4f,-0.6f},{0.6f,0.f},{-0.4f,0.6f}});
      break;
    case Control::Select:
      drawPolygon(p,center,s,{{-1.f,0.1f},{-0.7f,-0.2f},{-0.2f,0.3f},{-0.2f,0.9f}});
      drawPolygon(p,center,s,{{-0.2f,0.9f},{-0.2f,0.3f},{0.8f,-0.7f},{1.1f,-0.4f}});
      break;
    case Control::Close:
      drawPolygon(p,center,s,{{-0.9f,-0.7f},{-0.7f,-0.9f},{0.9f,0.7f},{0.7f,0.9f}});
      drawPolygon(p,center,s,{{0.7f,-0.9f},{0.9f,-0.7f},{-0.7f,0.9f},{-0.9f,0.7f}});
      break;
    case Control::Skip:
      drawPolygon(p,center,s,{{-0.9f,-0.8f},{0.f,0.f},{-0.9f,0.8f}});
      drawPolygon(p,center,s,{{0.f,-0.8f},{0.9f,0.f},{0.f,0.8f}});
      break;
    case Control::Up:
      drawPolygon(p,center,s,{{-1.f,0.5f},{0.f,-0.6f},{1.f,0.5f}});
      break;
    case Control::Down:
      drawPolygon(p,center,s,{{-1.f,-0.5f},{1.f,-0.5f},{0.f,0.6f}});
      break;
    default:
      break;
    }
  }

void TouchInput::paintWeaponMenu(Painter& p) const {
  const float scale   = Gothic::interfaceScale(this);
  const auto  choices = weaponChoices();
  const auto& fnt     = Resources::font(scale);
  for(size_t i=0; i<choices.size(); ++i) {
    const Rect r = weaponChoiceRect(i,choices);
    p.setBrush(Color(0,0,0, 0.6f));
    p.drawRect(r.x,r.y,r.w,r.h-int(2*scale));
    fnt.drawText(p,r.x+int(12*scale),r.y+(r.h+fnt.pixelSize())/2,choices[i].name);
    }
  }

void TouchInput::openConfirm() {
  Gothic::inst().pushPause();
  ctrl.clearInput();
  touches.clear();
  move        = KeyCodec::Idle;
  weaponMenu  = false;
  confirmLoad = true;
  update();
  }

void TouchInput::closeConfirm() {
  confirmLoad = false;
  Gothic::inst().popPause();
  update();
  }

void TouchInput::keyDownEvent(KeyEvent& e) {
  if(!isModal()) {
    e.ignore();
    return;
    }
  if(e.key==Event::K_ESCAPE)
    closeConfirm();
  }

void TouchInput::paintText(Painter& p, const Rect& r, std::string_view text) const {
  const auto& fnt = Resources::font(Gothic::interfaceScale(this));
  fnt.drawText(p,r.x+(r.w-fnt.textSize(text).w)/2,r.y+(r.h+fnt.pixelSize())/2,text);
  }

void TouchInput::paintButton(Painter& p, const Rect& r, std::string_view text) const {
  p.setBrush(Color(1,1,1, 0.2f));
  p.drawRect(r);
  paintText(p,r,text);
  }

Rect TouchInput::confirmRect() const {
  const float scale = Gothic::interfaceScale(this);
  const int   cw    = int(480*scale);
  const int   ch    = int(200*scale);
  return Rect((w()-cw)/2,(h()-ch)/2,cw,ch);
  }

Rect TouchInput::confirmButton(bool load) const {
  const Rect r    = confirmRect();
  const int  padd = r.h/20;
  return Rect(r.x+(load ? r.w/2 : 0)+padd,r.y+r.h*2/3+padd,r.w/2-2*padd,r.h/3-2*padd);
  }

void TouchInput::paintConfirm(Painter& p) const {
  const Rect r = confirmRect();
  p.setBrush(Color(0,0,0, 0.85f));
  p.drawRect(r);
  paintText(p,Rect(r.x,r.y,        r.w,r.h/3),"Load the quick save?");
  paintText(p,Rect(r.x,r.y+r.h/4,r.w,r.h/3),"Unsaved progress is lost.");
  paintButton(p,confirmButton(false),"Cancel");
  paintButton(p,confirmButton(true), "Load");
  }
