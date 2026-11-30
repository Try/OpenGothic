#include "parameterwidget.h"

#include <zenkit/Misc.hh>

#include <Tempest/Button>
#include <Tempest/CheckBox>
#include <Tempest/Label>
#include <Tempest/Log>
#include <Tempest/Painter>

#include "enumwidget.h"
#include "floatwidget.h"
#include "intwidget.h"
#include "ui/controls/checkwidget.h"
#include "ui/controls/meshwidget.h"
#include "ui/controls/sliderwidget.h"
#include "vecwidget.h"
#include "colorwidget.h"
#include "colorlistwidget.h"
#include "rangescalewidget.h"
#include "editablecombobox.h"
#include "stringwidget.h"

#include "project/projectmgr.h"
#include "ui/dragdrop.h"
#include "ui/projectitemview.h"
#include "ui/uihelper.h"
#include "utils/string_frm.h"
#include "assets.h"

#include <zenkit/vobs/VirtualObject.hh>

#include <algorithm>
#include <type_traits>

using namespace Tempest;

template<class Editor>
struct ParameterWidget::Base : ParameterWidget {
  template<class ... Args>
  Base(size_t pos, Args...a):ParameterWidget(), pos(pos) {
    auto& ic = Assets::inst().ic.up;
    auto& sp = ic.sprite(w(),h(),Icon::ST_Normal);

    auto& m = style().metrics();
    this->setSizePolicy(Preferred,Fixed);
    this->setSizeHint(Size(m.buttonSize,m.buttonSize));
    this->setLayout(Vertical);
    this->setMargins(Margin(sp.w()+8,0,0,0));
    edit = &addWidget(new Editor(a...));
    adjustSize();
    setupCallbacks(edit);
    }

  void setupCallbacks(Widget*) {}
  void setupCallbacks(VecWidget* w) {
    w->onResize.bind(this,&Base::adjustSize);
    }

  void adjustSize() {
    auto sz = UiHelper::wrapContent(*this, Vertical);
    setSizeHint(sz,margins());
    }

  Variant argv() const override {
    return implArgv(edit);
    }

  static Variant implArgv(const Widget*) {
    throw std::logic_error("unreachable");
    }

  static Variant implArgv(const VecWidget* e) {
    return Variant(e->value());
    }

  void setArgv(const Variant& v) override {
    implSetArgv(v,edit);
    }

  static void implSetArgv(const Variant&, Widget*) {
    throw std::logic_error("unreachable");
    }

  static void implSetArgv(const Variant& val, VecWidget* e) {
    if(auto i = val.get<int>())
      e->setValue(Vec4(float(*i),0,0,0));
    else if(auto f = val.get<float>())
      e->setValue(Vec4(*f,0,0,0));
    else if(auto v2 = val.get<Tempest::Vec2>())
      e->setValue(*v2);
    else if(auto v3 = val.get<Tempest::Vec3>())
      e->setValue(*v3);
    else if(auto v4 = val.get<Tempest::Vec4>())
      e->setValue(*v4);
    }

  static float toNumber(const Variant& val) {
    if(auto i = val.get<bool>())
      return (*i) ? 1.f : 0.f;
    if(auto i = val.get<int>())
      return float(*i);
    if(auto f = val.get<float>())
      return *f;
    return 0;
    }

  static std::string toString(const Variant& val) {
    if(auto i = val.get<std::string_view>())
      return std::string(*i);
    if(auto i = val.get<std::string>())
      return std::string(*i);
    return "";
    }

  Editor* edit = nullptr;
  size_t  pos = 0;
  };

struct ParameterWidget::EditBool : Base<CheckWidget> {
  EditBool(size_t pos, std::string_view name):Base(pos,name) {
    edit->onValueChanged.bind(this, &EditBool::commit);
    }

  void commit(size_t id) {
    Variant v;
    v.set(int(id));
    onChanged(pos,v,true);
    }

  Variant argv() const override {
    return Variant(int(edit->value() ? 1 : 0));
    }

  void setArgv(const Variant& v) override {
    edit->setValue(size_t(toNumber(v))!=0);
    }
  };

struct ParameterWidget::EditEnum : Base<EnumWidget> {
  EditEnum(size_t pos, std::string_view name):Base(pos,name) {
    edit->onItemSelected.bind(this, &EditEnum::commit);
    }

  void commit(size_t id) {
    Variant v;
    v.set(int(id));
    onChanged(pos,v,true);
    }

  Variant argv() const override {
    return Variant(int(edit->currentIndex()));
    }

  void setArgv(const Variant& v) override {
    edit->setCurrentIndex(size_t(toNumber(v)));
    }
  };

struct ParameterWidget::EditColorWidget : Base<ColorWidget> {
  EditColorWidget(size_t pos, std::string_view name):Base(pos,name) {
    edit->onValueModifyed.bind(this, &EditColorWidget::commit);
    }

  void commit(Vec4, bool commit) {
    onChanged(pos,argv(),commit);
    }

  Variant argv() const override {
    Variant v;
    v.set(edit->value());
    return v;
    }

  void setArgv(const Variant& v) override {
    if(auto v3 = v.get<Vec3>()) {
      edit->setValue(*v3);
      }
    if(auto cl = v.get<zenkit::Color>()) {
      edit->setValue(*cl);
      }
    }
  };

template<class Editor, class Value>
struct ParameterWidget::EditAnimationList : Base<Editor> {
  EditAnimationList(size_t pos, std::string_view name):Base<Editor>(pos,name) {
    this->edit->onValueModifyed.bind(this, &EditAnimationList::commit);
    this->edit->onResize.bind(this, &Base<Editor>::adjustSize);
    }

  Variant argv() const override {
    return Variant(this->edit->value());
    }

  void setArgv(const Variant& value) override {
    if(const auto* list = value.get<std::vector<Value>>())
      this->edit->setValue(*list);
    }

  void setDefaultColor(const zenkit::Color& color) override {
    if constexpr(std::is_same_v<Editor, ColorListWidget>)
      this->edit->setDefaultColor(color);
    }

  void setAnimationSmooth(bool smooth) override {
    if constexpr(std::is_same_v<Editor, ColorListWidget>)
      this->edit->setAsSmooth(smooth);
    }

  void commit(bool commit) {
    this->onChanged(this->pos, argv(), commit);
    }
  };

struct ParameterWidget::TriggerListToggle : Button {
  explicit TriggerListToggle(const ViewTriggerList& owner) : owner(owner) {
    setButtonType(T_FlatButton);
    setSizeHint(0, UiStyle::propertyRowHeight);
    setSizePolicy(Preferred, Fixed);
    }

  void paintEvent(PaintEvent& event) override;

  const ViewTriggerList& owner;
  };

struct ParameterWidget::ViewTriggerList : Base<Widget> {
  ViewTriggerList(size_t pos, std::string_view name) : Base(pos) {
    edit->setLayout(Vertical);
    edit->setSpacing(0);
    edit->setSizePolicy(Preferred, Fixed);

    auto& heading = edit->addWidget(new Widget());
    heading.setLayout(Horizontal);
    heading.setSizePolicy(Preferred, Fixed);
    heading.setMinimumSize(0, UiStyle::propertyRowHeight);
    heading.addWidget(new Label()).setText(name);
    toggle = &heading.addWidget(new TriggerListToggle(*this));
    toggle->onClick.bind(this, &ViewTriggerList::toggleExpanded);

    list = &edit->addWidget(new Widget());
    list->setLayout(Vertical);
    list->setSpacing(0);
    list->setSizePolicy(Preferred, Fixed);
    list->setVisible(false);
    syncSize();
    }

  Variant argv() const override {
    return Variant(names);
    }

  void setArgv(const Variant& value) override {
    const auto* entries = value.get<std::vector<std::string>>();
    names               = entries != nullptr ? *entries : std::vector<std::string>();
    list->removeAllWidgets();
    for(const auto& name : names) {
      auto& label = list->addWidget(new Label());
      label.setMinimumSize(0, UiStyle::propertyRowHeight);
      label.setText(name);
      }
    if(names.empty())
      list->setVisible(false);
    toggle->setEnabled(!names.empty());
    toggle->update();
    list->setMinimumSize(0, UiHelper::wrapContent(*list).h);
    syncSize();
    }

  void toggleExpanded() {
    list->setVisible(!list->isVisible());
    toggle->update();
    syncSize();
    }

  void syncSize() {
    edit->setMinimumSize(0, UiHelper::wrapContent(*edit).h);
    adjustSize();
    alignList();
    }

  void resizeEvent(SizeEvent&) override {
    alignList();
    }

  void alignList() {
    if(list==nullptr || !list->isVisible())
      return;
    const int left  = std::max(0, edit->widget(0).x() + toggle->x() - list->x());
    const int right = std::max(0, list->w() - left - toggle->w());
    list->setMargins(Margin(left, right, 0, 0));
    }

  Button*                  toggle = nullptr;
  Widget*                  list   = nullptr;
  std::vector<std::string> names;
  };

void ParameterWidget::TriggerListToggle::paintEvent(PaintEvent& event) {
  Button::paintEvent(event);
  Painter p(event);
  const auto& assets = Assets::inst();
  const auto  icon   = (owner.list->isVisible() ? assets.ic.up : assets.ic.down).sprite(w(), h(), Icon::ST_Normal);
  const int   x      = std::max(0, w() - icon.w() - 4);
  p.setBrush(icon);
  p.drawRect(x, (h() - icon.h()) / 2, icon.w(), icon.h());
  if(x <= 8)
    return;

  string_frm count("[trigger count: ", owner.names.size(), ']');
  p.setFont(assets.fntApp);
  p.setBrush(style().colors().text);
  p.drawText(4, 0, x - 8, h(), count, AlignVCenter);
  }

struct ParameterWidget::EditString : Base<StringWidget> {
  EditString(size_t pos, std::string_view name):Base(pos,name) {
    edit->onValueModifyed.bind(this, &EditString::commit);
    }

  void commit(std::string_view a, bool commit) {
    Variant v;
    v.set(std::string(a));
    onChanged(pos,v,commit);
    }

  Variant argv() const override {
    return Variant(std::string(edit->value()));
    }

  void setArgv(const Variant& v) override {
    edit->setValue(toString(v));
    }
  };

struct ParameterWidget::EditCombo : Base<EditableComboBox> {
  EditCombo(size_t pos, std::string_view name) : Base(pos, name) {
    edit->onCommit.bind(this, &EditCombo::commit);
    }

  void commit(std::string_view value) {
    onChanged(pos, Variant(std::string(value)), true);
    }

  Variant argv() const override {
    return Variant(std::string(edit->value()));
    }

  void setArgv(const Variant& value) override {
    edit->setValue(toString(value));
    }
  };

struct ParameterWidget::ProjectItems final : EditableComboBox::DataDelegate {
  explicit ProjectItems(ProjectItem root) : root(std::move(root)) {}

  size_t size() const override {
    return root.itemsCount();
    }

  EditableComboBox::Entry at(size_t index) const override {
    const auto entry = root.item(index);
    const auto item  = entry.type()==ProjectItem::T_ScriptItem ? entry.get<zenkit::IItem>() : nullptr;
    return {entry.name(), item ? std::string_view(item->description) : std::string_view()};
    }

  const ProjectItem root;
  };

struct ParameterWidget::EditItemInstance : EditCombo, DropReciver {
  EditItemInstance(size_t pos, std::string_view name) : EditCombo(pos, name) {
    edit->setDelegate(std::make_unique<ProjectItems>(ProjectMgr::inst().cItemRoot()));
    }

  private:
    const ProjectItemView* itemUnderDrop(DropOverEvent& e) const {
      const auto* item = dynamic_cast<const ProjectItemView*>(&e.drop());
      if(item==nullptr || item->it.type()!=ProjectItem::T_ScriptItem || !edit->rect().contains(e.pos()))
        return nullptr;
      return item;
      }

    void moveDropOver(DropOverEvent& e) override {
      if(itemUnderDrop(e)!=nullptr)
        e.accept();
      }

    void dropDone(DropOverEvent& e) override {
      const auto* item = itemUnderDrop(e);
      if(item==nullptr || item->it.name()==edit->value())
        return;
      edit->setValue(item->it.name());
      // Leave the drop unaccepted so DragDrop returns the source tile to the shelf.
      commit(edit->value());
      }
  };

struct ParameterWidget::StringList final : EditableComboBox::DataDelegate {
  explicit StringList(const std::vector<std::string>& names) : names(names) {}

  size_t size() const override {
    return names.size();
    }

  EditableComboBox::Entry at(size_t index) const override {
    return {names[index], {}};
    }

  const std::vector<std::string>& names;
  };

struct ParameterWidget::EditSound : EditCombo {
  EditSound(size_t pos, std::string_view name) : EditCombo(pos, name) {
    edit->setDelegate(std::make_unique<ProjectItems>(ProjectMgr::inst().soundRoot()));
    }
  };

struct ParameterWidget::EditScriptFunction : EditCombo {
  EditScriptFunction(size_t pos, std::string_view name) : EditCombo(pos, name) {
    edit->setDelegate(std::make_unique<StringList>(ProjectMgr::inst().scriptFunctions()));
    }
  };

struct ParameterWidget::EditMesh : Base<MeshWidget> {
  EditMesh(size_t pos, std::string_view name):Base(pos, name) {
    edit->onValueModifyed.bind(this, &EditMesh::commit);
    }

  void commit(const zenkit::Visual& a, bool commit) {
    Variant v;
    v.set(std::make_shared<zenkit::Visual>(a));
    onChanged(pos,v,commit);
    }

  Variant argv() const override {
    return Variant(std::make_shared<zenkit::Visual>(edit->value()));
    }

  void setArgv(const Variant& v) override {
    if(auto vis = v.get<std::shared_ptr<zenkit::Visual>>())
      edit->setValue(*vis); else
      Log::e("");
    }
  };

struct ParameterWidget::EditInt1 : Base<IntWidget> {
  EditInt1(size_t pos, std::string_view name):Base(pos,name) {
    edit->onValueModifyed.bind(this, &EditInt1::commit);
    }

  void commit(int32_t a, bool commit) {
    Variant v;
    v.set(a);
    onChanged(pos, v, commit);
    }

  Variant argv() const override {
    return Variant(edit->value());
    }

  void setArgv(const Variant& v) override {
    edit->setValue(int(toNumber(v)));
    }
  };

struct ParameterWidget::EditFloat1  : Base<SliderWidget> {
  EditFloat1(size_t pos, std::string_view name):Base(pos,name) {
    edit->setUndoRedoEnabled(false);
    edit->onValueModifyed.bind(this, &EditFloat1::commit);
    }

  void commit(float a,bool commit) {
    Variant v;
    v.set(float(a));
    onChanged(pos,v,commit);
    }

  Variant argv() const override {
    return Variant(edit->value());
    }

  void setArgv(const Variant& v) override {
    edit->setValue(toNumber(v));
    }
  };

struct ParameterWidget::EditFloat2  : Base<VecWidget> {
  EditFloat2(size_t pos, std::string_view name):Base(pos,name,2) {
    edit->onValueModifyed.bind(this, &EditFloat2::commit);
    }

  void commit(Vec4 a, bool commit) {
    Variant v;
    v.set(Vec2(a.x,a.y));
    onChanged(pos,v,commit);
    }
  };

struct ParameterWidget::EditFloat3  : Base<VecWidget> {
  EditFloat3(size_t pos, std::string_view name):Base(pos,name,3) {
    edit->onValueModifyed.bind(this, &EditFloat3::commit);
    }

  void commit(Vec4 a, bool commit) {
    Variant v;
    v.set(Vec3(a.x,a.y,a.z));
    onChanged(pos,v,commit);
    }
  };

struct ParameterWidget::EditFloat4  : Base<VecWidget> {
  EditFloat4(size_t pos, std::string_view name):Base(pos,name,4) {
    edit->onValueModifyed.bind(this, &EditFloat4::commit);
    }

  void commit(Vec4 a, bool commit) {
    Variant v;
    v.set(a);
    onChanged(pos,v,commit);
    }
  };


ParameterWidget* ParameterWidget::createEditor(const Property::Slot& s, const Variant& v, size_t id) {
  auto w = implCreateEditor(*s.type,s.name,s.enumValues,{},s.min,s.max,id);
  w->setArgv(v);
  return w;
  }

ParameterWidget* ParameterWidget::implCreateEditor(const Property::Type& type, std::string_view name,
                                                   const std::vector<std::string>& enumValues,
                                                   const std::vector<Tempest::Vec3>& clId,
                                                   const Vec4& min, const Vec4& max,
                                                   size_t pos) {
  if(&type==&Property::Type::Int1) {
    auto ret = new EditInt1(pos,name);
    return ret;
    }
  if(&type==&Property::Type::Enum || &type==&Property::Type::EnumSegmented) {
    auto ret = new EditEnum(pos,name);
    ret->edit->setItems(enumValues);
    if(&type==&Property::Type::EnumSegmented)
      ret->edit->setDisplayPolicy(EnumWidget::DisplayPolicy::Segment);
    return ret;
    }
  if(&type==&Property::Type::Color) {
    // auto ret = new EditTexture(pos,name);
    auto ret = new EditColorWidget(pos,name);
    return ret;
    }
  if(&type==&Property::Type::Bool1) {
    auto ret = new EditBool(pos,name);
    return ret;
    }
  if(&type==&Property::Type::Item)
    return new EditItemInstance(pos, name);
  if(&type==&Property::Type::Sound)
    return new EditSound(pos, name);
  if(&type==&Property::Type::Function)
    return new EditScriptFunction(pos, name);
  if(type.coreType==Property::CoreType::String) {
    auto ret = new EditString(pos, name);
    return ret;
    }
  if(&type==&Property::Type::Mesh) {
    auto ret = new EditMesh(pos, name);
    return ret;
    }

  const auto ctype = type.coreType;
  switch(ctype) {
    case Property::CoreType::ColorList:
      return new EditAnimationList<ColorListWidget,zenkit::Color>(pos, name);
    case Property::CoreType::RangeScale:
      return new EditAnimationList<RangeScaleWidget,float>(pos, name);
    case Property::CoreType::TriggerList:
      return new ViewTriggerList(pos, name);
    case Property::CoreType::Texture:
      return new ParameterWidget(); //TODO: edit texture
    case Property::CoreType::Vec1:
      return implVecEditor<EditFloat1,float>(type,name,min,max,pos);
    case Property::CoreType::Vec2:
      return implVecEditor<EditFloat2,Tempest::Vec2>(type,name,min,max,pos);
    case Property::CoreType::Vec3:
      return implVecEditor<EditFloat3,Tempest::Vec3>(type,name,min,max,pos);
    case Property::CoreType::Vec4:
      return implVecEditor<EditFloat4,Tempest::Vec4>(type,name,min,max,pos);
    default:
      return new ParameterWidget();
    }
  return new ParameterWidget();
  }

template<class Edit, class T>
ParameterWidget* ParameterWidget::implVecEditor(const Property::Type& type, std::string_view name,
                                                const Tempest::Vec4& min, const Tempest::Vec4& max, size_t pos) {
  auto ret = new Edit(pos,name);
  if(type.itype==Property::InputType::Int || type.itype==Property::InputType::Round)
    ret->edit->enableFloats(false);
  implSetSliderMinMax(ret,min,max);
  return ret;
  }

void ParameterWidget::implSetSliderMinMax(EditFloat1* e, const Vec4& min, const Vec4& max) {
  e->edit->setSliderMinMax(min.x,max.x);
  }

template<class Edit>
void ParameterWidget::implSetSliderMinMax(Edit* e, const Tempest::Vec4& min, const Tempest::Vec4& max) {
  e->edit->setSliderMinMax(min,max);
  }

Variant ParameterWidget::argv() const {
  return Variant();
  }

void ParameterWidget::setArgv(const Variant&) {
  }

void ParameterWidget::setDefaultColor(const zenkit::Color&) {
  }

void ParameterWidget::setAnimationSmooth(bool) {
  }
