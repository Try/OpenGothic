#pragma once

#include <Tempest/Widget>
#include <Tempest/Dialog>
#include <Tempest/Shortcut>

#include "marvin.h"

class MainWindow;
class PlayerControl;

class ConsoleWidget : public Tempest::Widget {
  public:
    ConsoleWidget(const MainWindow& owner, PlayerControl& player);
    ~ConsoleWidget();

    void printLine(std::string_view s);
    void close();
    int  exec();

  protected:
    void paintEvent    (Tempest::PaintEvent& e) override;
    void keyDownEvent  (Tempest::KeyEvent&   e) override;
    void keyRepeatEvent(Tempest::KeyEvent&   e) override;
    using Tempest::Widget::keyUpEvent;

    void updateSizeHint();

  private:
    struct Overlay;

    enum State {
      COMMAND_INPUT,
      VIEW_INSTANCE,
      };

    struct ScriptInstanceView {
      enum ViewMode {
        CLASS,
        ARRAY,
        };

      void keyDownEvent(Tempest::KeyEvent& e, ConsoleWidget& console);
      void paintEvent(Tempest::Painter& p, ConsoleWidget& console);
      bool canEdit() { return !entries.back().name.empty(); }

      ViewMode                                      mode = CLASS;
      size_t                                        firstVisibleIndex[2] = {};
      size_t                                        selectedIndex[2]     = {};
      ScriptInstanceEditor                          editor;
      std::vector<ScriptInstanceEditor::StringPair> entries;
      };

    using ViewMode = ScriptInstanceView::ViewMode;
    void                      openInstanceView(ScriptInstanceEditor&& b, std::string&& title);
    void                      closeInstanceView();
    void                      keyDownEvent(Tempest::KeyEvent& e, std::string& text);

    const MainWindow&         mainWindow;
    PlayerControl&            player;
    Tempest::UiOverlay*       overlay    = nullptr;
    const Tempest::Texture2d* background = nullptr;
    Tempest::Shortcut         closeSk;
    std::vector<std::string>  log, cmdHist;
    std::string               currCmd;
    size_t                    histPos = size_t(-1);
    size_t                    cursPos = 0;
    Marvin                    marvin;
    ScriptInstanceView        instanceView;
    State                     state = COMMAND_INPUT;
  };
