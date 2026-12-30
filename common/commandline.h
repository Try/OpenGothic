#pragma once

#include <Tempest/Platform>
#include <Tempest/Dir>

#include <cstdint>
#include <stdexcept>
#include <string>

#include "game/constants.h"

class VersionInfo;
class GothicNotFoundException : std::logic_error {
  using logic_error::logic_error;
  };

class CommandLine {
  public:
    CommandLine(int argc,const char** argv);
    static const CommandLine& inst();

    enum GraphicBackend : uint8_t {
      Vulkan,
      DirectX12
      };
    auto                graphicsApi() const -> GraphicBackend;
    std::u16string_view rootPath() const;
    std::u16string      scriptPath() const;
    std::u16string      scriptPath(ScriptLang lang) const;
    std::u16string      cutscenePath() const;
    std::u16string      cutscenePath(ScriptLang lang) const;
    std::u16string_view modPath() const { return gmod; }
    std::u16string      nestedPath(const std::initializer_list<const char16_t*> &name, Tempest::Dir::FileType type) const;

    bool                isDevMode()         const { return devmode;      }
    bool                isValidationMode()  const { return isDebug;      }
    bool                isWindowMode()      const { return isWindow;     }
    bool                isRayQuery()        const { return isRQuery;     }
    bool                isPathTrace()       const { return isPt;         }
    GiMethod            isRtGi()            const { return isGi;         }
    bool                isMeshShading()     const { return isMeshSh;     }
    bool                isBindless()        const { return isBindlessSh; }
    ShadowMethod        isShadowsEnabled()  const { return shadowEnable; }
    ShadowMethod        isShadowsDisabled() const { return shadowDisable; }
    bool                doStartMenu()       const { return !noMenu;      }
    Benchmark           isBenchmarkMode()   const { return isBenchmark;  }
    bool                doForceG1()         const { return forceG1;      }
    bool                doForceG2()         const { return forceG2;      }
    bool                doForceG2NR()       const { return forceG2NR;    }
    AaPreset            aaPreset()          const { return aaPresetId;   }
    std::string_view    defaultSave()       const { return saveDef;      }

    std::string         wrldDef;

  private:
    struct Args;

    bool                validateGothicPath() const;

    GraphicBackend      graphics = GraphicBackend::Vulkan;
    std::u16string      gpath, gmod;
    std::u16string      gscript;
    std::u16string      gcutscene;
    std::string         saveDef;
    bool                devmode       = false;
    bool                noMenu        = false;
    Benchmark           isBenchmark   = Benchmark::None;
    bool                isWindow      = false;
    bool                isDebug       = false;
#if defined(__OSX__) || defined(__ANDROID__)
    bool                isRQuery      = false;
    bool                isMeshSh      = false;
#else
    bool                isRQuery      = true;
    bool                isMeshSh      = true;
#endif
    bool                isBindlessSh  = true;
    bool                isPt          = false;
    GiMethod            isGi          = GiMethod::None;
    ShadowMethod        shadowEnable  = ShadowMethod::None;
    ShadowMethod        shadowDisable = ShadowMethod::None;
    bool                forceG1       = false;
    bool                forceG2       = false;
    bool                forceG2NR     = false;
    AaPreset            aaPresetId    = AaPreset::OFF;
    };

