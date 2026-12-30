#include "consolewidget.h"

#include <Tempest/Painter>
#include <Tempest/UiOverlay>
#include <Tempest/Application>

#include "mainwindow.h"
#include "utils/gthfont.h"
#include "resources.h"
#include "gothic.h"
#include "build.h"

using namespace Tempest;

struct ConsoleWidget::Overlay : public Tempest::UiOverlay {
  ConsoleWidget& owner;

  Overlay(ConsoleWidget& owner):owner(owner){
    setMargins(owner.mainWindow.margins());
    }

  void mouseDownEvent(MouseEvent& e) override {
    e.accept();
    }

  void mouseMoveEvent(MouseEvent& e) override {
    e.accept();
    }

  void mouseWheelEvent(MouseEvent& e) override {
    e.accept();
    }

  void metricsEvent(DisplayMetricsEvent& event) override {
    setMargins(event.safeAreaMargins);
    }

  void keyDownEvent(Tempest::KeyEvent& e) override {
    owner.keyDownEvent(e);
    e.accept();
    }

  void keyRepeatEvent(Tempest::KeyEvent& e) override {
    owner.keyRepeatEvent(e);
    e.accept();
    }

  void keyUpEvent(Tempest::KeyEvent& e) override {
    owner.keyUpEvent(e);
    e.accept();
    }

  void closeEvent(Tempest::CloseEvent& e) override {
    e.ignore();
    }
  };

ConsoleWidget::ConsoleWidget(const MainWindow& owner, PlayerControl& player)
  :mainWindow(owner), player(player) {
  updateSizeHint();

  setMargins(Margin(8,8,8,8));
  setSizePolicy(Fixed);

  log.emplace_back(appBuild);
  log.emplace_back("");

  closeSk = Shortcut(*this, Event::M_NoModifier, Event::K_F2);
  closeSk.onActivated.bind(this, &ConsoleWidget::close);

  background = Resources::loadTexture("CONSOLE.TGA");

  marvin.print.bind(this, &ConsoleWidget::printLine);
  marvin.onInstanceEdit = [this](ScriptInstanceEditor&& editor, std::string&& title) {
                          openInstanceView(std::move(editor), std::move(title));
                          };
  marvin.playerFocus = [this]() { return this->player.focus(); };
  }

ConsoleWidget::~ConsoleWidget() {
  close();
  }

void ConsoleWidget::close() {
  if(overlay==nullptr)
    return;
  Tempest::UiOverlay* ov = overlay;
  overlay = nullptr;

  setVisible(false);
  CloseEvent e;
  this->closeEvent(e);

  ov->takeWidget(this);
  delete ov;
  }

int ConsoleWidget::exec() {
  if(overlay==nullptr){
    overlay = new Overlay(*this);

    SystemApi::addOverlay(std::move(overlay));
    overlay->setLayout(Vertical);
    overlay->addWidget(this);
    overlay->addWidget(new Widget());
    }

  updateSizeHint();
  setVisible(true);
  while(overlay && Application::isRunning()) {
    Application::processEvents();
    }
  return 0;
  }

void ConsoleWidget::openInstanceView(ScriptInstanceEditor&& instanceEditor, std::string&& title) {
  state               = VIEW_INSTANCE;
  instanceView.editor = std::move(instanceEditor);
  instanceView.editor.populateClassEntries(instanceView.entries);
  instanceView.entries.front().name = std::move(title);
  updateSizeHint();
  }

void ConsoleWidget::closeInstanceView() {
  instanceView = {};
  state        = COMMAND_INPUT;
  updateSizeHint();
  }

void ConsoleWidget::paintEvent(PaintEvent& e) {
  Painter p(e);
  if(background!=nullptr)
    p.setBrush(*background);
  p.drawRect(0,0,w(),h(),
             0,0,p.brush().w(),p.brush().h());

  if(state==VIEW_INSTANCE) {
    instanceView.paintEvent(p, *this);
    update();
    return;
    }

  const float scale = Gothic::interfaceScale(&mainWindow);
  auto& fnt = Resources::font(scale);
  int   y   = h() - margins().bottom;

  for(size_t i=log.size(); i>0;) {
    --i;
    fnt.drawText(p, margins().left, y, log[i]);
    y-=fnt.pixelSize();
    if(i+1==log.size()) {
      int x = margins().left + fnt.textSize(log[i].data(),log[i].data()+cursPos).w;
      float a = float(Application::tickCount()%2000)/2000.f;
      p.setBrush(Color(1,1,1,a));
      p.drawRect(x,y,1,fnt.pixelSize());
      update();
      }
    if(y<0)
      break;
    }
  }

void ConsoleWidget::ScriptInstanceView::paintEvent(Painter& p, ConsoleWidget& console) {
  auto&       margins = console.margins();
  int         w       = console.w();
  int         h       = console.h();
  const float scale   = Gothic::interfaceScale(&console);
  auto&       fnt     = Resources::font(scale);
  auto&       title   = entries.front().name;
  fnt.drawText(p, std::max(margins.left, (w - fnt.textSize(title).w) / 2), margins.top + fnt.pixelSize(), title);

  int alignWidth = 0;
  for(size_t i = 0; i < entries.size() - 2; ++i)
    alignWidth = std::max(alignWidth, fnt.textSize(entries[i + 1].name).w);
  const char* marker          = "> ";
  const char* eqText          = " = ";
  int         markerWidth     = fnt.textSize(marker, marker + 2).w;
  int         eqWidth         = fnt.textSize(eqText, eqText + 3).w;
  int         eqX             = margins.left + markerWidth + alignWidth;
  int         displayableRows = (h - margins.top - margins.bottom - 2 * fnt.pixelSize()) / fnt.pixelSize();
  size_t      idx             = mode == ARRAY ? 1 : 0;
  for(int i=0; i<displayableRows; ++i) {
    size_t rowIndex = firstVisibleIndex[idx] + size_t(i);
    if(rowIndex >= entries.size() - 2)
      break;
    auto& entry = entries[rowIndex + 1];
    int   y     = margins.top + fnt.pixelSize() * (i + 2);
    if(rowIndex == selectedIndex[idx])
      fnt.drawText(p, margins.left, y, marker);
    fnt.drawText(p, margins.left + markerWidth, y, entry.name);
    fnt.drawText(p, eqX, y, eqText);
    fnt.drawText(p, eqX + eqWidth, y, entry.value);
    }

  if(!canEdit())
    return;
  auto& edit = entries.back();
  int   y    = h - margins.bottom;
  int   x    = margins.left + fnt.textSize(edit.name).w + eqWidth;
  fnt.drawText(p, margins.left, y, edit.name);
  fnt.drawText(p, margins.left + fnt.textSize(edit.name).w, y, eqText);
  fnt.drawText(p, x, y, edit.value);
  x += fnt.textSize(edit.value.data(), edit.value.data() + console.cursPos).w;
  p.setBrush(Color(1, 1, 1, float(Application::tickCount() % 2000) / 2000.f));
  p.drawRect(x, h - margins.bottom - fnt.pixelSize(), 1, fnt.pixelSize());
  }

void ConsoleWidget::keyDownEvent(KeyEvent& e) {
  if(Event::K_F1<=e.key && e.key<=Event::K_F12) {
    e.ignore();
    return;
    }

  if(state==VIEW_INSTANCE) {
    instanceView.keyDownEvent(e, *this);
    return;
    }

  if(e.key==Event::K_ESCAPE) {
    close();
    }

  if(e.key==Event::K_Up) {
    histPos++;
    if(histPos<cmdHist.size()) {
      if(histPos==0)
        currCmd = log.back();
      log.back() = cmdHist[cmdHist.size()-1-histPos];
      cursPos    = log.back().size();
      }
    else {
      histPos = size_t(cmdHist.size()-1);
      }
    return;
    }
  if(e.key==Event::K_Down) {
    if(histPos==size_t(-1))
      return;
    histPos--;
    if(histPos<cmdHist.size())
      log.back() = cmdHist[cmdHist.size()-1-histPos];
    else
      log.back() = currCmd;
    cursPos = log.back().size();
    return;
    }

  if(e.key==Event::K_C && (e.modifier&Event::M_Command)==Event::M_Command) {
    log.emplace_back("");
    cursPos = 0;
    currCmd = "";
    histPos = size_t(-1);
    return;
    }

  if(e.key==Event::K_Tab) {
    if(log.back().size()>0 && marvin.autoComplete(log.back()))
      cursPos = log.back().size();
    return;
    }
  if(e.key==Event::K_Return) {
    if(log.back().size()>0) {
      const auto   cmd   = log.back();
      const size_t cmdId = log.size()-1;
      cmdHist.emplace_back(cmd);
      log.push_back("");
      if(!marvin.exec(cmd) && cmdId<log.size()) {
        log[cmdId] = "Unknown command : " + cmd;
        }
      cursPos = 0;
      currCmd = "";
      histPos = size_t(-1);
      }
    return;
    }

  keyDownEvent(e, log.back());
  }

void ConsoleWidget::keyDownEvent(Tempest::KeyEvent& e, std::string& str) {
  if(e.key==Event::K_Left) {
    if(cursPos > 0)
      --cursPos;
    return;
    }
  if(e.key==Event::K_Right) {
    if(cursPos < str.size())
      ++cursPos;
    return;
    }
  if(e.key == Event::K_Back) {
    if(cursPos > 0)
      str.erase(--cursPos, 1);
    return;
    }
  if(e.key == Event::K_Delete) {
    if(cursPos < str.size())
      str.erase(cursPos, 1);
    return;
    }

  char ch = '\0';
  if(('a' <= e.code && e.code <= 'z') || ('A' <= e.code && e.code <= 'Z') || ('0' <= e.code && e.code <= '9') ||
     e.code == ' ' || e.code == '.' || e.code == '_' || e.code == '-')
    ch = char(e.code);
  if(ch=='\0')
    return;
  str.insert(cursPos, 1, ch);
  ++cursPos;
  }

void ConsoleWidget::ScriptInstanceView::keyDownEvent(KeyEvent& e, ConsoleWidget& console) {
  auto& cursPos     = console.cursPos;
  auto  idx         = mode == CLASS ? 0 : 1;
  auto& selectedIdx = selectedIndex[idx];
  if(e.key == Event::K_Return) {
    if(canEdit()) {
      if(editor.setValue(selectedIndex[0], entries.back().value,selectedIndex[1])) {
        entries[selectedIdx + 1].value = entries.back().value;
        entries.back().clear();
        cursPos = 0;
        }
      return;
      }

    if(mode == CLASS && editor.populateArrayEntries(entries, selectedIdx))
      mode = ARRAY;
    else
      entries.back().name = entries[selectedIdx + 1].name;
    return;
    }

  if(e.key == Event::K_ESCAPE) {
    if(canEdit()) {
      entries.back().clear();
      cursPos = 0;
      }
    else if(mode==ARRAY) {
      editor.populateClassEntries(entries);
      selectedIndex[1]     = 0;
      firstVisibleIndex[1] = 0;
      mode                 = CLASS;
      }
    else {
      console.closeInstanceView();
      }
    return;
    }

  if((e.key == Event::K_Up || e.key == Event::K_Down) && !canEdit()) {
    size_t      count           = entries.size() - 2;
    size_t      step            = e.key == Event::K_Up ? count - 1 : 1;
    auto&       topIdx          = firstVisibleIndex[idx];
    const float scale           = Gothic::interfaceScale(&console.mainWindow);
    auto&       fnt             = Resources::font(scale);
    size_t      displayableRows = size_t(
        (console.h() - console.margins().top - console.margins().bottom - 2 * fnt.pixelSize()) / fnt.pixelSize());
    selectedIdx = (selectedIdx + step) % count;
    if(selectedIdx < topIdx)
      topIdx = selectedIdx;
    else if(selectedIdx >= topIdx + displayableRows)
      topIdx = selectedIdx - displayableRows + 1;
    return;
    }

  if(canEdit())
    console.keyDownEvent(e, entries.back().value);
  }

void ConsoleWidget::keyRepeatEvent(KeyEvent& e) {
  keyDownEvent(e);
  }

void ConsoleWidget::printLine(std::string_view s) {
  auto cmd = std::move(log.back());
  log.back() = s;
  log.emplace_back(std::move(cmd));
  }

void ConsoleWidget::updateSizeHint() {
  const float scale = Gothic::interfaceScale(this);
  if(state == COMMAND_INPUT)
    setSizeHint(int(1024 * scale), int(256 * scale)); else
    setSizeHint(int(768 * scale), int(356 * scale));
  }
