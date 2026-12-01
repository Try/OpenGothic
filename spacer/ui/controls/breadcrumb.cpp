#include "breadcrumb.h"

#include <Tempest/Button>
#include <Tempest/Label>
#include <utility>

#include "assets.h"

using namespace Tempest;

struct Breadcrumb::Segment : Button {
  Segment(Breadcrumb& owner, size_t index) : owner(owner), index(index) {
    auto font = Assets::inst().fntSmall;
    font.setBold(index + 1 == owner.segments.size());
    setFont(font);
    setText(owner.segments[index]);
    setButtonType(T_FlatButton);
    setSizePolicy(Fixed, Fixed);
    }

  void emitClick() override {
    owner.onItemSelected(index);
    }

  void mouseDownEvent(MouseEvent& e) override {
    if(e.button != Event::ButtonLeft) {
      e.ignore();
      return;
      }
    Button::mouseDownEvent(e);
    }

  Breadcrumb&  owner;
  const size_t index;
  };

struct Breadcrumb::Delegate : ListDelegate {
  explicit Delegate(Breadcrumb& owner) : owner(owner) {}

  size_t size() const override {
    return owner.segments.empty() ? 0 : owner.segments.size() * 2 - 1;
    }

  Widget* createView(size_t i) override {
    if(i % 2 == 0)
      return new Segment(owner, i / 2);

    auto label = new Label();
    label->setFont(Assets::inst().fntSmall);
    label->setSizePolicy(Fixed, Fixed);
    label->setMargins(Margin(8, 0, 8, 0));
    label->setTextColor(Color(0.65f));
    label->setText("/");
    return label;
    }

  Breadcrumb& owner;
  };

Breadcrumb::Breadcrumb() : ListView(Horizontal) {
  centralWidget().setSpacing(0);
  setDelegate(new Delegate(*this));
  }

void Breadcrumb::setPath(std::vector<std::string> segments) {
  if(this->segments == segments)
    return;
  this->segments = std::move(segments);
  invalidateView();
  }
