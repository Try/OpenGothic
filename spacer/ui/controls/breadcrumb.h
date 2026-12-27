#pragma once

#include <Tempest/ListView>

#include <string>
#include <vector>

class Breadcrumb : public Tempest::ListView {
  public:
    Breadcrumb();

    void setPath(std::vector<std::string> segments);

  private:
    struct Segment;
    struct Delegate;

    std::vector<std::string> segments;
  };
