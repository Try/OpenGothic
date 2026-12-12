#include "soundfx.h"

#include <cctype>

#include "game/definitions/sounddefinitions.h"
#include "resources.h"
#include "utils/fileext.h"
#include "utils/string_frm.h"

SoundFx::SoundFx(const SoundDefinitions& sfxDef, std::string_view name) {
  loadVariants(sfxDef, name);
  if(!inst.empty())
    return;

  std::string upper(name);
  for(auto& ch : upper)
    ch = char(std::toupper(static_cast<unsigned char>(ch)));
  if(upper != name)
    loadVariants(sfxDef, upper);

  if(inst.empty() && FileExt::hasExt(upper, "WAV") && Resources::hasFile(upper))
    inst.push_back({std::move(upper), 1.f/127.f});
  }

void SoundFx::loadVariants(const SoundDefinitions& sfxDef, std::string_view name) {
  if(auto* sfx = sfxDef.find(name); sfx != nullptr && !sfx->file.empty())
    inst.push_back({sfx->file, float(sfx->vol)/127.f, sfx->loop != 0});

  for(int i = 1; i < 100; ++i) {
    auto* sfx = sfxDef.find(string_frm(name, "_A", i));
    if(sfx == nullptr)
      break;
    if(!sfx->file.empty())
      inst.push_back({sfx->file, float(sfx->vol)/127.f, sfx->loop != 0});
    }
  }
