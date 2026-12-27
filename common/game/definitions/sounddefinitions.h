#pragma once

#include <zenkit/addon/daedalus.hh>

#include <unordered_map>

class SoundDefinitions final {
  public:
    SoundDefinitions();

    auto find(std::string_view name) const -> const zenkit::ISoundEffect*;

  private:
    std::unordered_map<std::string, std::shared_ptr<zenkit::ISoundEffect>> sfx;
  };

