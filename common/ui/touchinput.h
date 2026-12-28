#pragma once

#include <Tempest/Signal>
#include <Tempest/Widget>

#include <string_view>
#include <vector>

#include "utils/keycodec.h"

class DialogMenu;
class DocumentMenu;
class InventoryMenu;
class MenuRoot;
class PlayerControl;
class VideoWidget;

class TouchInput : public Tempest::Widget {
  public:
    TouchInput(PlayerControl& ctrl, DialogMenu& dialogs, InventoryMenu& inventory, DocumentMenu& document,
               MenuRoot& rootMenu, VideoWidget& video);

    Tempest::Signal<void(KeyCodec::Action)> onMenu;
    Tempest::Signal<void(Tempest::Point)>   onLook;

    void tick(uint64_t dt);
    bool isModal() const { return confirmLoad; }
    void keyDownEvent(Tempest::KeyEvent& e) override;

  protected:
    void paintEvent(Tempest::PaintEvent& e) override;
    void mouseDownEvent(Tempest::MouseEvent& e) override;
    void mouseDragEvent(Tempest::MouseEvent& e) override;
    void mouseUpEvent(Tempest::MouseEvent& e) override;

  private:
    enum class Mode : uint8_t {
      None,
      Game,
      Dialog,
      Inventory,
      Document,
      Menu,
      Video,
      ConfirmLoad,
      };

    enum class Control : uint8_t {
      None,
      Stick,
      Look,

      Action,
      Jump,
      Sneak,
      Weapon,
      SwingL,
      SwingR,
      Parade,

      Menu,
      Inventory,
      QuickSave,
      QuickLoad,
      Close,

      Skip,
      Up,
      Down,
      Select,

      Last
      };

    struct Touch {
      int            id      = -1;
      Control        control = Control::None;
      Tempest::Point origin;
      Tempest::Point pos;
      uint64_t       time     = 0;
      bool           moved    = false;
      bool           released = false;
      bool           ticked   = false;
      };

    struct WeaponChoice {
      KeyCodec::Action action = KeyCodec::Idle;
      std::string_view name;
      };

    PlayerControl&     ctrl;
    DialogMenu&        dialogs;
    InventoryMenu&     inventory;
    DocumentMenu&      document;
    MenuRoot&          rootMenu;
    VideoWidget&       video;

    std::vector<Touch> touches;
    KeyCodec::Action   move       = KeyCodec::Idle;
    bool               weaponMenu = false;
    Tempest::PointF    lookRest;

    bool               confirmLoad = false;

    auto               mode() const -> Mode;
    bool               isVisible(Control c, Mode m) const;
    auto               controlAt(const Tempest::Point& pos, Mode m) const -> Control;
    auto               controlRect(Control c) const -> Tempest::Rect;
    int                stickRadius() const;
    auto               stickCenter() const -> Tempest::Point;
    auto               stickOffset() const -> Tempest::PointF;
    bool               isStickTurning() const;
    auto               stickDirection() const -> KeyCodec::Action;
    void               turn(uint64_t dt);
    void               setMove(KeyCodec::Action next);

    static auto        keyAction(Control c) -> KeyCodec::Action;
    void               sendMenuKey(Tempest::Event::KeyType key);
    void               onPressed(Control c);
    void               onReleased(const Touch& t);

    auto               weaponChoices() const -> std::vector<WeaponChoice>;
    auto               weaponChoiceRect(size_t id, const std::vector<WeaponChoice>& choices) const -> Tempest::Rect;
    auto               weaponAt(const Tempest::Point& pos) const -> KeyCodec::Action;
    void               selectWeapon(KeyCodec::Action a);

    void               openConfirm();
    void               closeConfirm();
    auto               confirmRect() const -> Tempest::Rect;
    auto               confirmButton(bool load) const -> Tempest::Rect;
    void               paintConfirm(Tempest::Painter& p) const;
    void               paintButton(Tempest::Painter& p, const Tempest::Rect& r, std::string_view text) const;
    void               paintText(Tempest::Painter& p, const Tempest::Rect& r, std::string_view text) const;

    void               paintStick(Tempest::Painter& p) const;
    void               paintControl(Tempest::Painter& p, Control c) const;
    void               paintWeaponMenu(Tempest::Painter& p) const;
  };
