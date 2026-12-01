#include "shelf.h"

#include <Tempest/ListView>
#include <Tempest/Painter>
#include <Tempest/ScrollBar>
#include <algorithm>
#include <cctype>
#include <functional>

#include "project/projectmgr.h"
#include "ui/controls/breadcrumb.h"
#include "ui/controls/searchline.h"
#include "ui/projectitemview.h"
#include "ui/rootview.h"
#include "resources.h"

#include "assets.h"

using namespace Tempest;

template<class Control>
struct Shelf::LeftClickControl : Control {
  void mouseDownEvent(MouseEvent& e) override {
    if(e.button != Event::ButtonLeft) {
      e.ignore();
      return;
      }
    Control::mouseDownEvent(e);
    }
  };

struct Shelf::Item : ProjectItemView {
  enum {
    Marg    = 2,
    DefSize = 128,
    TextSz  = 16,

    Height  = DefSize+Marg*2+TextSz
    };

  Item(const ProjectItem& it, bool prettyName):ProjectItemView(it), prettyName(prettyName) {
    if(prettyName)
      setText(it.displayName()); else
      setText(it.name());
    setDepth(it.depth());
    resize(DefSize+Marg*2,Height);
    }

  void paintEvent(Tempest::PaintEvent& e) override {
    if(isDedicatedPaint())
      return;
    Painter p(e);
    paint(p);
    }

  bool isDedicatedPaint() {
    return state().moveOver && !isDrag();
    }

  void mouseDownEvent(MouseEvent& e) override {
    if(e.button != Event::ButtonLeft) {
      e.ignore();
      return;
      }
    ProjectItemView::mouseDownEvent(e);
    }

  void paint(Painter& p) {
    p.setFont(Assets::inst().fntSmall);

    auto sz = p.font().textSize(w()-Marg*2, text());

    if(state().moveOver && !isDrag()) {
      p.setBrush(Color(0.27f,0.27f,0.27f,1));
      p.drawRect(Rect(0,0,w(),h()+(sz.h-TextSz)));
      p.setBrush(Color(1,1,1,1));
      } else {
      style().draw(p,static_cast<Button*>(nullptr),Style::E_Background,
                   state(),Rect(0,0,w(),h()+(sz.h-TextSz)),Style::Extra(*this));
      }

    if(it.type()==ProjectItem::T_Project) {
      drawIcon(p, Assets::inst().ic.file_project);
      }
    else if(it.type()==ProjectItem::T_Dir) {
      drawIcon(p, Assets::inst().ic.folder_large);
      }
    else if(it.type()==ProjectItem::T_StaticMesh || it.type()==ProjectItem::T_AnimMesh ||
            it.type()==ProjectItem::T_ScriptItem) {
      auto pr = it.preview();
      if(pr!=nullptr)
        drawIcon(p, *pr); else
        drawIcon(p, Assets::inst().ic.file_large);
      }
    else if(it.type()==ProjectItem::T_Script) {
      drawIcon(p, Assets::inst().ic.file_script);
      }
    else if(it.type()==ProjectItem::T_Texture) {
      auto pr = it.preview();
      if(pr!=nullptr)
        drawIcon(p, *pr); else
        drawIcon(p, Assets::inst().ic.file_large);
      }
    else {
      drawIcon(p, Assets::inst().ic.file_large);
      }
    p.drawText(Marg, Marg+DefSize+TextSz, w()-Marg*2, h()+(sz.h-TextSz), text(), AlignHCenter);
    }

  void drawIcon(Painter& p, const Icon& ic) {
    auto sp = ic.sprite(w(),h(),Icon::ST_Normal);
    p.setBrush(sp);
    p.drawRect(Marg+(DefSize-sp.w())/2,Marg+(DefSize-sp.h())/2,sp.w(),sp.h());
    }

  void drawIcon(Painter& p, const Texture2d& sp) {
    auto  sz = sp.size();
    if(sz.isEmpty())
      return;
    float k      = std::min(1.f, std::min(float(DefSize)/sz.w, float(DefSize)/sz.h));
    auto  scaled = Size(int(sz.w*k), int(sz.h*k));
    p.setBrush(sp);
    p.drawRect(Marg+(DefSize-scaled.w)/2,Marg+(DefSize-scaled.h)/2, scaled.w, scaled.h,
               0,0,sz.w,sz.h);
    }

  void updateDisplay() {
    if(!prettyName)
      return;
    setText(it.displayName());
    }

  bool prettyName = false;
  };

struct Shelf::Central : Widget {
  public:
    struct Layout : Tempest::Layout {
      Layout(Central& owner):owner(owner){};
      void applyLayout() override {
        owner.doLayout();
        }
      Central& owner;
      };

    Central(Shelf& owner):owner(owner) {
      setLayout(new Layout(*this));
      setMargins(Margin(4,4,4,4));
      // ProjectMgr::inst().onProjectChange.bind(this,&Central::refreshProject);
      // ProjectMgr::inst().onFilesysChange.bind(this,&Central::refreshFileTree);
      }

    void setCategory(size_t id) {
      switch(id) {
        case 0:
          filterFn = [](const ProjectItem&)    { return true; };
          break;
        case 1:
          filterFn = [](const ProjectItem& it) { return it.type()==ProjectItem::T_StaticMesh ||
                                                        it.type()==ProjectItem::T_AnimMesh; };
          break;
        case 2:
          filterFn = [](const ProjectItem& it) { return it.type()==ProjectItem::T_Texture; };
          break;
        case 3:
        case 4:
        case 5:
          filterFn = [](const ProjectItem& it) { return true; };
          break;
        default:
          filterFn = [](const ProjectItem&)    { return false; };
          break;
        }
      index();
      }

    void setSearch(const TextModel& text) {
      query.assign(text.c_str(), text.size());
      owner.scroll->setValue(0);
      index();
      }

    void clear() {
      for(auto i:items)
        delete i;
      items.clear();
      }

    void refreshProject() {
      owner.subdir.clear();
      refreshFileTree();
      }

    void refreshFileTree() {
      // if(!ProjectMgr::inst().hasVisibleProject())
      //   return;
      while(owner.subdir.size()>0) {
        auto& it = owner.subdir.back();
        if(Resources::vdfsIndex().resolve(it.path())==nullptr) {
          owner.subdir.pop_back();
          continue;
          }
        break;
        }
      if(owner.subdir.size()==0)
        owner.subdir.push_back(ProjectMgr::inst().vdf(0));
      owner.scroll->setValue(0);
      owner.updatePath();
      index();
      }

    void doLayout() {
      if(lockLayout)
        return;
      lockLayout = true;
      Point p = {margins().left,margins().top};
      int   h = 0;
      const int width = this->w();

      for(auto i:items) {
        if(h>0 && p.x+i->w()+margins().right>width) {
          p.x  = margins().left;
          p.y += h + spacing();
          h = 0;
          }
        i->setPosition(p);
        p.x += i->w()+spacing();
        h = std::max(h,i->h());
        }
      resize(width,h+p.y);
      lockLayout = false;
      }

  private:
    void dispatchPaintEvent(PaintEvent& e) override {
      Widget::dispatchPaintEvent(e);
      for(auto& i:items)
        if(i->isDedicatedPaint()) {
          Painter p(e);
          p.setScissor(-x(),-y(),owner.w(),owner.h());
          p.translate(i->pos());
          i->paint(p);
          }
      }

    ProjectItem currentFolder() const {
      if(owner.subdir.size()==0)
        return ProjectMgr::inst().vdf(0);
      return owner.subdir.back();
      }

    size_t currentFolderDepth() const {
      if(owner.subdir.size()<=1)
        return 0; //root
      return owner.subdir.back().depth()+1;
      }

    void index() {
      lockLayout = true;
      clear();

      auto& pro = ProjectMgr::inst();
      if(proj<ProjectMgr::inst().vdfCount()) {
        if(!owner.showByType)
          indexFolder();
        else if(owner.categoryId==3)
          indexType(ProjectMgr::inst().cItemRoot());
        else if(owner.categoryId==4)
          indexType(ProjectMgr::inst().lightsRoot());
        else if(owner.categoryId==5)
          indexType(ProjectMgr::inst().scriptRoot());
        else
          indexType(ProjectMgr::inst().vdf(proj));
        }

      lockLayout = false;
      doLayout();
      owner.doLayout();
      }

    void indexFolder() {
      const auto folder = currentFolder();
      for(size_t i=0; i<folder.itemsCount(); ++i) {
        auto itm = folder.item(i);
        if(filterFn(itm)) {
          auto& w = addWidget(new Item(itm,owner.showByType));
          w.onClick.bind(&owner,&Shelf::onItem);
          items.push_back(&w);
          }
        }
      }

    void indexType(const ProjectItem& folder) {
      for(size_t i=0; i<folder.itemsCount(); ++i) {
        auto itm = folder.item(i);
        if(itm.type()==ProjectItem::T_Dir) {
          indexType(itm);
          }
        else if(filterFn(itm) && matchesSearch(itm.displayName())) {
          auto& w = addWidget(new Item(itm,owner.showByType));
          w.onClick.bind(&owner,&Shelf::onItem);
          items.push_back(&w);
          }
        }
      }

    bool matchesSearch(std::string_view name) const {
      if(query.empty())
        return true;
      const auto match = std::search(name.begin(), name.end(), query.begin(), query.end(),
                                     [](unsigned char a, unsigned char b) {
        return std::tolower(a)==std::tolower(b);
        });
      return match!=name.end();
      }

    void resizeEvent(Tempest::SizeEvent&) override {
      doLayout();
      }

    Shelf&              owner;
    std::vector<Item*>  items;
    size_t              proj       = 0;
    bool                lockLayout = false;

    std::function<bool(const ProjectItem& it)> filterFn;
    std::string                               query;
  };

struct Shelf::Box : Widget {
  void paintEvent(Tempest::PaintEvent &e) override {
    Painter p(e);
    p.setBrush(Assets::inst().colors.workspaceD);
    p.drawRect(0,0,w(),h());
    }
  };

struct Shelf::Row : LeftClickControl<Button> {
  Row(Shelf& owner, std::string_view title, size_t pos) : owner(owner), pos(pos) {
    setFont(Assets::inst().fntSmall);
    setText(title);
    setButtonType(Button::T_FlatButton);
    }

  void paintEvent(Tempest::PaintEvent &e) override {
    Button::paintEvent(e);
    Tempest::Painter p(e);

    if(owner.categoryId==pos) {
      p.setPen(Assets::inst().colors.highlight);
      p.drawLine(0,0,w(),0);
      p.drawLine(0,h()-1,w(),h()-1);
      p.drawLine(0,1,0,h()-1);
      p.drawLine(w()-1,1,w()-1,h()-1);
      }
    }

  void emitClick() override {
    owner.setCategory(pos);
    }

  Shelf& owner;
  size_t pos = 0;
  };

struct Shelf::Delegate : Tempest::ListDelegate {
  constexpr static std::string_view txt[7] = {
    "Files",
    "Meshes",
    "Textures",
    "Items",
    "Light presets",
    "Script",
    "UI",
    };

  Delegate(Shelf& owner):owner(owner){}
  size_t size() const override {
    return std::extent<decltype(txt)>::value;
    }
  Widget* createView(size_t i) override {
    return new Row(owner, txt[i], i);
    }
  Shelf& owner;
  };

Shelf::Shelf() {
  category    = &addWidget(new ListView());
  auto& right =  addWidget(new Widget());

  auto& top = right.addWidget(new Widget());
  auto  fnt = Assets::inst().fntSmall;
  fnt.setBold(true);

  addItm = &top.addWidget(new LeftClickControl<Button>());
  addItm->setFont(fnt);
  addItm->setText("Add new");
  addItm->setSizePolicy(Fixed,Fixed);
  addItm->onClick.bind(&RootView::inst(), &RootView::onNewFile);

  path = &top.addWidget(new Breadcrumb());
  path->onItemSelected.bind(this,&Shelf::setSubdir);

  search = &top.addWidget(new SearchLine("Search assets"));
  search->setSizePolicy(Preferred,Preferred);

  top.setMinimumSize(0,27);
  top.setSizePolicy(Preferred,Fixed);
  top.setLayout(Horizontal);
  top.setSpacing(8);

  box      = &right.addWidget(new Box());
  cen      = &box->addWidget(new Central(*this));
  scroll   = &box->addWidget(new LeftClickControl<ScrollBar>());

  search->onTextChanged.bind(cen, &Central::setSearch);
  category->setDelegate(new Delegate(*this));
  scroll->onValueChanged.bind(this,&Shelf::onScroll);

  setMargins(Margin(4,4,0,4));
  box->setLayout(Horizontal);
  right.setLayout(Vertical);
  setLayout(Horizontal);

  invalidate();
  }

void Shelf::clear() {
  backHistory.clear();
  forwardHistory.clear();
  subdir.clear();
  subdir.push_back(ProjectItem());
  setCategory(0);
  // cen->clear();
  cen->refreshFileTree();
  doLayout();
  }

void Shelf::invalidate() {
  backHistory.clear();
  forwardHistory.clear();
  subdir.clear();
  subdir.push_back(ProjectMgr::inst().vdf(0));
  setCategory(0);

  cen->refreshFileTree();
  doLayout();
  }

void Shelf::onItem(Widget*, const ProjectItem& itm) {
  if(itm.type()==ProjectItem::T_Dir) {
    rememberFolder();
    subdir.push_back(itm);
    cen->refreshFileTree();
    doLayout();
    } else {
    onItemSelected(itm);
    }
  }

void Shelf::resizeEvent(SizeEvent&) {
  doLayout();
  }

void Shelf::mouseDownEvent(MouseEvent& e) {
  e.accept();
  }

void Shelf::mouseUpEvent(MouseEvent& e) {
  if(showByType)
    return;
  if(e.button == Event::ButtonBack)
    navigateHistory(backHistory, forwardHistory);
  else if(e.button == Event::ButtonForward)
    navigateHistory(forwardHistory, backHistory);
  }

void Shelf::mouseWheelEvent(MouseEvent& e) {
  scroll->setValue(scroll->value()-e.delta);
  }

void Shelf::onScroll(int v) {
  cen->setPosition(0,-v);
  }

void Shelf::setCategory(size_t id) {
  if(categoryId==id)
    return;
  categoryId   = id;
  showByType = (categoryId!=0);

  addItm->setVisible(!showByType);
  path  ->setVisible(!showByType);
  search->setVisible(showByType);

  cen->setCategory(id);
  cen->refreshFileTree();
  }

void Shelf::setSubdir(size_t id) {
  if(id+1>=subdir.size())
    return;
  rememberFolder();
  subdir.resize(id+1);
  cen->refreshFileTree();
  }

void Shelf::rememberFolder() {
  backHistory.push_back(subdir);
  forwardHistory.clear();
  }

void Shelf::navigateHistory(std::vector<FolderPath>& from, std::vector<FolderPath>& to) {
  if(from.empty())
    return;
  to.push_back(std::move(subdir));
  subdir = std::move(from.back());
  from.pop_back();
  cen->refreshFileTree();
  }

void Shelf::updatePath() {
  std::vector<std::string> segments;
  segments.reserve(subdir.size());
  for(const auto& item : subdir)
    segments.emplace_back(item.name());
  if(!segments.empty())
    segments.front() = "All";
  path->setPath(std::move(segments));
  }

void Shelf::doLayout() {
  if(w() < h()) {
    category->setMinimumSize(0,34);
    category->setSizePolicy(Preferred,Fixed);
    category->setLayout(Horizontal);
    setLayout(Vertical);
    } else {
    category->setMinimumSize(100,0);
    category->setSizePolicy(Fixed,Preferred);
    category->setLayout(Vertical);
    setLayout(Horizontal);
    }
  scroll->setVisible(false);
  cen->doLayout();
  if(cen->h()>box->h()) {
    scroll->setVisible(true);
    cen->doLayout();
    }
  scroll->setRange(0,std::max(0,cen->h()-box->h()));
  onScroll(scroll->value());
  }

size_t Shelf::findRootItem() const {
  return 0;
  }
