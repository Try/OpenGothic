#include "editablecombobox.h"

#include <Tempest/Application>
#include <Tempest/Layout>
#include <Tempest/Painter>
#include <Tempest/TextModel>
#include <Tempest/Panel>
#include <Tempest/ScrollBar>
#include <Tempest/UiOverlay>

#include <algorithm>
#include <cctype>
#include <vector>

#include "assets.h"
#include "ui/uistyle.h"

using namespace Tempest;

static bool matches(std::string_view text, std::string_view query) {
  return query.empty() || std::search(text.begin(), text.end(), query.begin(), query.end(),
    [](unsigned char a, unsigned char b) { return std::tolower(a)==std::tolower(b); })!=text.end();
  }

struct EditableComboBox::Results final : Panel {
  explicit Results(Popup& popup) : popup(popup) {
    setLayout(new Layout());
    setMargins(Margin(4));
    addWidget(&bar);
    bar.setFocusPolicy(NoFocus);
    bar.onValueChanged.bind(this, &Results::scrollChanged);
    }

  void reset() {
    pressed = -1;
    mouse   = {-1, -1};
    wheelRemainder = 0;
    configureScroll();
    bar.setValue(0);
    update();
    }

  void reveal(int row) {
    const int top = row*UiStyle::propertyRowHeight;
    bar.setValue(std::clamp(bar.value(), std::min(top, std::max(0, top+UiStyle::propertyRowHeight-viewport().h)), top));
    update();
    }

  Rect viewport() const {
    auto area = clientRect();
    area.w = std::max(0, bar.isVisible() ? bar.x()-area.x : area.w);
    area.h = std::max(0, area.h);
    return area;
    }

  void configureScroll();

  void resizeEvent(SizeEvent&) override {
    configureScroll();
    }

  void scrollChanged(int) {
    pressed = -1;
    update();
    }

  int rowAt(Point point) const;

  void mouseDownEvent(MouseEvent& e) override {
    if(e.button!=Event::ButtonLeft) {
      e.ignore();
      return;
      }
    mouse   = e.pos();
    pressed = rowAt(mouse);
    update();
    }

  void mouseUpEvent(MouseEvent& e) override;

  void mouseMoveEvent(MouseEvent& e) override {
    mouse = e.pos();
    e.accept();
    update();
    }

  void mouseLeaveEvent(MouseEvent&) override {
    mouse = {-1, -1};
    update();
    }

  void mouseWheelEvent(MouseEvent& e) override {
    if(bar.maxValue()==0)
      return;
    constexpr int units = 120;
    const int64_t position = int64_t(bar.value())*units+wheelRemainder;
    const int64_t limit    = int64_t(bar.maxValue())*units;
    const int64_t next     = std::clamp(position-int64_t(e.delta)*48, int64_t(0), limit);
    wheelRemainder = int(next%units);
    bar.setValue(int(next/units));
    e.accept();
    }

  void paintEvent(PaintEvent& e) override;

  Popup&    popup;
  ScrollBar bar{Vertical};
  Point     mouse{-1, -1};
  int       pressed = -1;
  int       wheelRemainder = 0;
  };

class EditableComboBox::Popup final : public UiOverlay {
  public:
    explicit Popup(EditableComboBox& owner) : owner(owner), panel(*this) {
      setStyle(&owner.style());
      addWidget(&panel);
      }

    void populate(bool filtering) {
      selected = -1;
      rows.clear();
      typed    = owner.edit.text().c_str();
      filtered = filtering && !typed.empty();
      if(filtered) {
        bool         exact = false;
        const size_t count = owner.data->size();
        for(size_t i=0; i<count; ++i) {
          const auto entry = owner.data->at(i);
          exact |= entry.value==typed;
          if(matches(entry.value, typed) || matches(entry.name, typed))
            rows.push_back(i);
          }
        if(!exact)
          rows.push_back(customRow);
        }

      panel.setVisible(true);
      position();
      panel.reset();
      updateWindow();
      }

    bool isOpen() const { return panel.isVisible(); }

    void hide() {
      panel.setVisible(false);
      updateWindow();
      }

    void step(int delta) {
      if(rowCount()==0)
        return;
      const int last  = int(rowCount())-1;
      const int first = delta>0 ? 0 : last;
      selected = selected<0 ? first : std::clamp(selected+delta, 0, last);
      panel.reveal(selected);
      }

    bool choose() {
      if(selected<0)
        return false;
      choose(selected);
      return true;
      }

  private:
    friend struct Results;

    static constexpr size_t customRow = size_t(-1);

    size_t rowCount() const {
      return filtered ? rows.size() : owner.data->size();
      }

    size_t entryIndex(size_t row) const {
      return filtered ? rows[row] : row;
      }

    void choose(int row) {
      const auto index = entryIndex(size_t(row));
      owner.commit(index==customRow ? typed : std::string(owner.data->at(index).value));
      }

    void position() {
      const auto  anchor = owner.field.mapToRoot(Point(owner.field.w(), 0));
      const int   width  = std::min(w(), std::max(owner.field.w(), 320));
      const int   count  = int(std::clamp<size_t>(rowCount(), 1, 8));
      const int   height = std::min(h(), panel.margins().yMargin() + count*UiStyle::propertyRowHeight);
      const int   x      = std::clamp(anchor.x-width, 0, w()-width);
      const int   below  = anchor.y+owner.field.h();
      const int   y      = below+height<=h() ? below : anchor.y-height;
      panel.setGeometry(x, std::clamp(y, 0, h()-height), width, height);
      }

    void resizeEvent(SizeEvent&) override {
      position();
      }

    void mouseDownEvent(MouseEvent& e) override {
      if(isOpen() && panel.rect().contains(e.pos())) {
        e.accept();
        return;
        }

      const auto arrow = owner.arrow.mapToRoot(Point());
      if(isOpen() && !Rect(arrow.x, arrow.y, owner.arrow.w(), owner.arrow.h()).contains(e.pos()))
        owner.cancel();
      e.ignore();
      }

    void mouseWheelEvent(MouseEvent& e) override {
      if(isOpen() && panel.rect().contains(e.pos())) {
        e.accept();
        return;
        }
      if(isOpen())
        owner.cancel();
      e.ignore();
      }

    EditableComboBox&   owner;
    std::vector<size_t> rows;
    std::string         typed;
    int                 selected = -1;
    bool                filtered = false;
    Results             panel;
  };

void EditableComboBox::Results::configureScroll() {
  const auto area   = clientRect();
  const int  height = std::max(0, area.h);
  const int  width  = std::clamp(style().metrics().scrollbarSize, 0, std::max(0, area.w));
  const int  total  = int(popup.rowCount())*UiStyle::propertyRowHeight;
  const int  end    = std::max(0, total-height);
  bar.setVisible(width>0 && height>0 && end>0);
  bar.setGeometry(area.x+area.w-width, area.y, width, height);
  bar.setRange(0, end);
  bar.setSmallStep(UiStyle::propertyRowHeight);
  bar.setLargeStep(std::max(1, height));
  if(end>0)
    bar.setCentralButtonSize(int(int64_t(bar.centralAreaSize())*height/total));
  bar.update();
  }

int EditableComboBox::Results::rowAt(Point point) const {
  const auto area = viewport();
  if(!area.contains(point))
    return -1;
  const int row = (bar.value()+point.y-area.y)/UiStyle::propertyRowHeight;
  return row<int(popup.rowCount()) ? row : -1;
  }

void EditableComboBox::Results::mouseUpEvent(MouseEvent& e) {
  if(e.button!=Event::ButtonLeft || pressed<0) {
    e.ignore();
    return;
    }
  const int row = pressed;
  pressed = -1;
  mouse   = e.pos();
  update();
  if(row==rowAt(mouse))
    popup.choose(row);
  }

void EditableComboBox::Results::paintEvent(PaintEvent& e) {
  Painter p(e);
  style().draw(p, this, Style::E_MenuBackground, state(), Rect(0, 0, w(), h()), Style::Extra(*this));
  const auto area = viewport();
  const auto clip = p.scissor().intersected(area);
  if(clip.w<=0 || clip.h<=0)
    return;
  p.setScissor(clip);

  TextModel text;
  text.setFont(Application::font());
  const Style::Extra extra(*this);
  if(popup.rowCount()==0) {
    text.setText("No items available");
    style().draw(p, text, Style::TE_LabelTitle, state(), Rect(area.x, area.y, area.w, UiStyle::propertyRowHeight), extra);
    return;
    }

  const int offset  = bar.value();
  const int hovered = rowAt(mouse);
  const int first   = (offset+clip.y-area.y)/UiStyle::propertyRowHeight;
  const int last    = std::min(int(popup.rowCount()), (offset+clip.y-area.y+clip.h-1)/UiStyle::propertyRowHeight+1);
  for(int i=first; i<last; ++i) {
    const Rect bounds(area.x, area.y+i*UiStyle::propertyRowHeight-offset, area.w, UiStyle::propertyRowHeight);
    const auto index  = popup.entryIndex(size_t(i));
    const auto entry  = index==Popup::customRow ? Entry{popup.typed, {}} : popup.owner.data->at(index);
    const bool marked = popup.selected>=0 ? i==popup.selected : !popup.filtered && entry.value==popup.typed;
    if(marked || i==hovered) {
      p.setBrush(Color(i==pressed && i==hovered ? 0.32f : 0.36f));
      p.drawRect(bounds);
      }
    if(index==Popup::customRow) {
      text.setText("Use typed name: " + popup.typed);
      }
    else if(entry.name.empty()) {
      text.setText(entry.value);
      }
    else {
      text.setText(std::string(entry.name) + "  (" + std::string(entry.value) + ")");
      }
    style().draw(p, text, Style::TE_LabelTitle, state(), bounds, extra);
    }
  }

void EditableComboBox::DropButton::setOpen(bool value) {
  open = value;
  update();
  }

void EditableComboBox::DropButton::paintEvent(PaintEvent& e) {
  if(open) {
    Painter p(e);
    p.setBrush(Assets::inst().colors.menu);
    p.drawRect(0, 0, w(), h());
    }
  Button::paintEvent(e);
  }

EditableComboBox::EditableComboBox(std::string_view name) {
  setLayout(Horizontal);
  setSizePolicy(Preferred, Fixed);
  setSizeHint(0, UiStyle::propertyRowHeight);

  addWidget(&label);
  label.setText(name);

  addWidget(&field);
  field.setLayout(Horizontal);
  field.setSpacing(0);
  field.addWidget(&edit);
  field.addWidget(&arrow);
  arrow.setMinimumSize(UiStyle::propertyRowHeight, UiStyle::propertyRowHeight);
  arrow.setSizePolicy(Fixed, Preferred);
  arrow.setIcon(Assets::inst().ic.tri_open_small);
  arrow.setButtonType(Button::T_FlatButton);
  arrow.setFocusPolicy(NoFocus);
  arrow.onClick.bind(this, &EditableComboBox::toggle);
  popupCleanup.timeout.bind(this, &EditableComboBox::releasePopup);

  edit.setUndoRedoEnabled(false);
  edit.onTextEdited.bind(this, &EditableComboBox::filter);
  }

EditableComboBox::~EditableComboBox() = default;

void EditableComboBox::setDelegate(std::unique_ptr<DataDelegate> source) {
  close();
  data = source ? std::move(source) : std::make_unique<DataDelegate>();
  }

void EditableComboBox::setValue(std::string_view value) {
  close();
  assigned = value;
  edit.setText(assigned);
  }

std::string_view EditableComboBox::value() const {
  return assigned;
  }

void EditableComboBox::toggle() {
  edit.setFocus(true);
  if(popup && popup->isOpen())
    close(); else
    show(false);
  }

void EditableComboBox::filter(const TextModel&) {
  show(true);
  }

void EditableComboBox::show(bool filtering) {
  popupCleanup.stop();
  if(!popup) {
    popup = std::make_unique<Popup>(*this);
    SystemApi::addOverlay(popup.get());
    }
  popup->populate(filtering);
  arrow.setOpen(true);
  }

void EditableComboBox::close() {
  if(popup && popup->isOpen()) {
    popup->hide();
    // The event dispatcher may still be iterating its overlay list.
    popupCleanup.start(0);
    }
  arrow.setOpen(false);
  }

void EditableComboBox::releasePopup() {
  popupCleanup.stop();
  popup.reset();
  }

void EditableComboBox::cancel() {
  close();
  if(assigned!=edit.text().c_str())
    edit.setText(assigned);
  }

void EditableComboBox::commit(std::string value) {
  close();
  if(value==assigned)
    return;
  assigned = std::move(value);
  edit.setText(assigned);
  onCommit(assigned);
  }

void EditableComboBox::TextField::keyDownEvent(KeyEvent& e) {
  if(e.key==Event::K_ESCAPE) {
    owner.cancel();
    return;
    }
  if(e.key==Event::K_Return) {
    if(!owner.popup || !owner.popup->isOpen() || !owner.popup->choose())
      owner.commit(text().c_str());
    return;
    }
  if(e.key==Event::K_Down || e.key==Event::K_Up) {
    if(!owner.popup || !owner.popup->isOpen())
      owner.show(owner.assigned!=text().c_str());
    owner.popup->step(e.key==Event::K_Down ? 1 : -1);
    return;
    }
  LineEdit::keyDownEvent(e);
  }

void EditableComboBox::TextField::keyRepeatEvent(KeyEvent& e) {
  if(e.key==Event::K_Up || e.key==Event::K_Down)
    keyDownEvent(e); else
    LineEdit::keyRepeatEvent(e);
  }

void EditableComboBox::TextField::focusEvent(FocusEvent& e) {
  LineEdit::focusEvent(e);
  if(e.in) {
    setSelection(0, text().size());
    update();
    } else {
    owner.cancel();
    }
  }
