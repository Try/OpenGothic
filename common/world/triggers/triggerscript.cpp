#include "triggerscript.h"

#include <zenkit/vobs/Trigger.hh>
#include <Tempest/Log>

#include "world/objects/npc.h"
#include "world/world.h"

TriggerScript::TriggerScript(Vob* parent, World &world, const zenkit::VTriggerScript& data, Flags flags)
  :AbstractTrigger(parent,world,data,flags) {
  function = data.function;
  }

void TriggerScript::onTrigger(const TriggerEvent &evt) {
  AbstractTrigger::onTrigger(evt);
  try {
    if(!function.empty()) {
      auto npc = evt.npc!=nullptr ? evt.npc : world.player();
      world.script().invokeState(npc!=nullptr ? npc->handlePtr() : nullptr, nullptr, function.c_str());
      }
    }
  catch(const std::exception& e){
    Tempest::Log::e("Triggerscript: \"", vobName, "\" - ", e.what());
    }
  }
