#pragma once

#include <Tempest/SoundEffect>
#include <Tempest/Sound>
#include <vector>

#include <zenkit/addon/daedalus.hh>

class GSoundEffect;
class SoundDefinitions;

class SoundFx {
  public:
  SoundFx(const SoundDefinitions& sfxDef, std::string_view tagname);
  SoundFx(Tempest::Sound&& raw);
  SoundFx(SoundFx&&)            = default;
  SoundFx& operator=(SoundFx&&) = default;

  Tempest::SoundEffect load(Tempest::SoundDevice& dev, bool& loop) const;

  private:
    struct SoundVar {
      SoundVar()=default;
      SoundVar(const zenkit::ISoundEffect& sfx,Tempest::Sound&& snd);
      SoundVar(const float vol,Tempest::Sound&& snd);

      Tempest::Sound snd;
      float          vol  = 0.5f;
      bool           loop = false;
      };
    void implLoad(const SoundDefinitions& sfxDef, std::string_view name);
    void loadVariants(const SoundDefinitions& sfxDef, std::string_view name);

    std::vector<SoundVar> inst;
    };

