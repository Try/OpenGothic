#pragma once

#include <Tempest/Vec>
#include <Tempest/Signal>
#include <string>
#include <vector>
#include "world/world.h"

class ScriptInstanceEditor {
  public:
    struct StringPair {
      std::string name;
      std::string value;
      void clear() { name.clear(); value.clear(); }
      };

    ScriptInstanceEditor() = default;
    ScriptInstanceEditor(std::shared_ptr<zenkit::DaedalusInstance> instance,
                         std::vector<zenkit::DaedalusSymbol*>      members);

    bool populateArrayEntries(std::vector<StringPair>& entries, size_t index) const;
    void populateClassEntries(std::vector<StringPair>& entries) const;
    bool setValue(size_t memberIndex, std::string_view value, size_t index);

  private:
    std::string                               symbolValue(zenkit::DaedalusSymbol& symbol, size_t index = 0) const;
    std::shared_ptr<zenkit::DaedalusInstance> instance;
    std::vector<zenkit::DaedalusSymbol*>      members;
  };

class Marvin {
  public:
    Marvin();

    Tempest::Signal<void(std::string_view)> print;
    std::function<void(ScriptInstanceEditor&&, std::string&&)> onInstanceEdit;
    std::function<Focus()>                                     playerFocus;

    bool autoComplete(std::string& v);
    bool exec(std::string_view v);

  private:
    enum CmdType {
      C_None,
      C_Incomplete,
      C_Extra,
      C_Invalid,

      // gdb-like
      C_PrintVar,
      C_SetVar,
      C_EditAbilities,
      C_EditFocus,

      // rendering
      C_ToggleFrame,
      C_ToggleShowRay,
      C_ToggleVobBox,

      // game
      C_ToggleDesktop,
      C_ToggleTime,
      C_TimeMultiplyer,
      C_TimeRealtime,
      // npc
      C_CheatFull,
      C_CheatGod,
      C_Kill,
      // camera
      C_CamAutoswitch,
      C_CamMode,
      C_ToggleCamDebug,
      C_ToggleCamera,
      C_ToggleInertia,
      C_ZToggleTimeDemo,

      C_ZTrigger,
      C_ZUntrigger,

      C_AiGoTo,
      C_GoToPos,
      C_GoToVob,
      C_GoToWayPoint,
      C_GoToCamera,

      C_SetTime,

      C_Insert,
      C_PlayAni,

      // opengothic specific
      C_ToggleGI,
      C_ToggleVsm,
      C_ToggleRtsm,
      C_TogglePathtrace,
      };

    struct Cmd {
      std::string_view cmd  = "";
      CmdType          type = C_None;
      };

    struct CmdVal {
      CmdVal() = default;
      CmdVal(CmdType t){ cmd.type = t; };
      CmdVal(Cmd cmd):cmd(cmd) {};

      Cmd              cmd;
      std::string_view complete = "";
      bool             fullword = false;

      std::string_view argv[4]  = {};
      };

    CmdVal recognize(std::string_view v);
    CmdVal isMatch(std::string_view inp, const Cmd& cmd) const;
    auto   completeInstanceName(std::string_view inp, bool& fullword) const -> std::string_view;

    bool   addItemOrNpcBySymbolName(World* world, std::string_view name, const Tempest::Vec3& at);
    bool   printVariable           (World* world, std::string_view name);
    bool   setVariable             (World* world, std::string_view name, std::string_view value);
    bool   setTime                 (World& world, std::string_view hh, std::string_view mm);
    bool   goToVob                 (World& world, Npc& player, Camera& c, std::string_view name, size_t n);
    bool   startInstanceEdit       (World& world, std::shared_ptr<zenkit::DaedalusInstance> instance);

    std::vector<Cmd> cmd;
  };
