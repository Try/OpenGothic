#pragma once

#include <Tempest/ListView>
#include <Tempest/Widget>

#include "project/projectitem.h"

class Breadcrumb;
class SearchLine;

class Shelf : public Tempest::Widget {
  public:
    Shelf();

    void clear();
    void invalidate();

    Tempest::Signal<void(const ProjectItem&)> onItemSelected;

  private:
    struct Item;
    struct Central;
    struct Box;
    struct Row;
    struct Delegate;
    template<class Control>
    struct LeftClickControl;

    using FolderPath = std::vector<ProjectItem>;

    void onItem(Widget*, const ProjectItem& it);
    void resizeEvent(Tempest::SizeEvent&) override;
    void mouseDownEvent(Tempest::MouseEvent &e) override;
    void mouseUpEvent(Tempest::MouseEvent &e) override;
    void mouseWheelEvent(Tempest::MouseEvent &event) override;
    void onScroll(int v);
    void setCategory(size_t id);
    void setSubdir(size_t id);
    void rememberFolder();
    void navigateHistory(std::vector<FolderPath>& from, std::vector<FolderPath>& to);
    void updatePath();
    void doLayout();

    size_t findRootItem() const;

    Tempest::ListView*  category = nullptr;
    Breadcrumb*         path     = nullptr;
    SearchLine*         search   = nullptr;
    Widget*             box      = nullptr;
    Central*            cen      = nullptr;
    Tempest::ScrollBar* scroll   = nullptr;

    Tempest::Button*    addItm   = nullptr;

    FolderPath              subdir;
    std::vector<FolderPath> backHistory;
    std::vector<FolderPath> forwardHistory;

    size_t              categoryId = -1;
    bool                showByType = false;
  };

