#pragma once

#include <Tempest/Fence>
#include <Tempest/Shortcut>

#include "ui/editors/baseeditor.h"
#include "ui/dragdrop.h"
#include "ui/dialogs/viewportsettingsmenu.h"

#include "graphics/renderer.h"
#include "objects/worldedit.h"
#include "utils/keycodec.h"
#include "command.h"
#include "camera.h"

class WorldEdit;
class PropertyDelegate;
class VobTreeView;
class SearchLine;

class Variant;
class RayQuery;

class WorldEditor: public BaseEditor,
                   public DropReciver {
  public:
    WorldEditor();
    ~WorldEditor() override;

    void focusVobSearch();

  protected:
    std::string_view title() const override;
    BaseTool*        createToolpanel(ToolWindow::Tool tool) override;

    void undo() override;
    void redo() override;
    bool hasUnsavedChanges() const override;
    void preload(ProjectItem& it) const override;
    bool load(ProjectItem& it)override;

    void keyDownEvent(Tempest::KeyEvent& e) override;
    void keyUpEvent  (Tempest::KeyEvent& e) override;

    void mouseDownEvent(Tempest::MouseEvent& e) override;
    void mouseUpEvent  (Tempest::MouseEvent& e) override;
    void mouseDragEvent(Tempest::MouseEvent& e) override;

    void moveDropOver (DropOverEvent& ev) override;
    void moveDropLeave(DropOverEvent& ev) override;
    void dropDone     (DropOverEvent& ev) override;

    void paintEvent(Tempest::PaintEvent& e) override;
    void resizeEvent(Tempest::SizeEvent& e) override;

  private:
    struct Gizmo;
    struct ViewportLayout;
    struct ViewportSettingsButton;
    struct VobFocusButton;
    struct VobClassFilterButton;

    struct Anim {
      public:
        void start(Tempest::Vec3 from, Tempest::Vec3 to, uint64_t now);
        bool tick (Camera& camera, uint64_t now);

      private:
        Tempest::Vec3 from    = {};
        Tempest::Vec3 to      = {};
        uint64_t      started = 0;
        bool          active  = false;
      };

    enum class GizmoMode : int32_t {
      Drag,
      Rotate,
      Scale,
      };

    enum class State : uint32_t {
      T_Idle,
      T_WASD,
      T_DragX,
      T_DragY,
      T_DragZ,
      T_DragXY,
      T_DragYZ,
      T_DragZX,
      T_RotX,
      T_RotY,
      T_RotZ,
      };

    void load(std::string_view wname);
    void update3d(Tempest::Encoder<Tempest::CommandBuffer>& cmd, uint8_t cmdId);
    void processKeyboard(Tempest::KeyEvent& e);
    void tickCamera(uint64_t dt);
    void focusCameraOnVob();
    void tick();
    void showViewportSettings();

    int  gizmoQuery(Tempest::Point mpos) const;
    auto rayQuery(Tempest::Point mpos) -> RayQuery;
    void placeDecal(const RayQuery& query);
    static uint32_t dragAxes(State st);
    bool dragVob(Tempest::Point mpos, WorldEdit::Vob& vob, State st, bool init = false);
    void rotateVob(Tempest::Point mpos, WorldEdit::Vob& vob, State st, bool init = false);
    void deleteVob();
    void selectVob(WorldEdit::Vob* vob);
    void setVobProperty(std::unique_ptr<Command::Action<WorldEdit>>& cmd, bool commit);
    void drawGizmo     (Tempest::Encoder<Tempest::CommandBuffer>& cmd) const;
    void drawGizmoGuide(Tempest::Encoder<Tempest::CommandBuffer>& cmd, Tempest::Vec3 origin) const;
    void drawLightsHud(Tempest::Encoder<Tempest::CommandBuffer>& cmd) const;

    Tempest::Shortcut          onDelete;
    struct GizmoState {
      Tempest::Vec3      pos0;
      Tempest::Vec3      ang0;
      Tempest::Matrix4x4 rot0;
      };

    Tempest::Timer             timer;
    Camera                     camera;
    Anim                       cameraAnim;
    std::shared_ptr<WorldEdit> level;

    State                          state     = State::T_Idle;
    GizmoMode                      gizmoMode = GizmoMode::Drag;
    GizmoState                     gizmoState;
    ViewportSettingsMenu::Settings viewportSettings;
    ViewportSettingsButton*        viewportSettingsButton = nullptr;
    uint64_t                       viewportTicks = 0;
    uint64_t                       lastTimerTick = 0;

    Tempest::Fence         fence   [Resources::MaxFramesInFlight];
    Tempest::CommandBuffer commands[Resources::MaxFramesInFlight];
    uint8_t                cmdId = 0;

    Tempest::Attachment    sceneImage;
    Renderer               renderer;

    bool                   ctrl[KeyCodec::Last] = {};
    Tempest::Point         mpos = {};

    Command::UndoStack<WorldEdit> timeline;

    WorldEdit::Vob*        selVob           = nullptr;
    VobTreeView*           vobTree          = nullptr;
    SearchLine*            vobSearch        = nullptr;
    PropertyDelegate*      propertyDelegate = nullptr;

    std::unique_ptr<WorldEdit::Vob> insertVob;
    MeshObjects::Mesh      selectedVobBevel;
  };
