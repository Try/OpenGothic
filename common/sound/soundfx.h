#pragma once

#include <string>
#include <vector>

class SoundDefinitions;

class SoundFx {
  public:
    struct SoundVar {
      std::string file;
      float       vol  = 1.f;
      bool        loop = false;
      };

    SoundFx(const SoundDefinitions& sfxDef, std::string_view name);

    auto variants() const -> const std::vector<SoundVar>& { return inst; }

  private:
    void loadVariants(const SoundDefinitions& sfxDef, std::string_view name);

    std::vector<SoundVar> inst;
  };
