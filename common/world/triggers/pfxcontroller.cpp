#include "pfxcontroller.h"

#include "world/world.h"
#include "graphics/pfx/particlefx.h"
#include "game/serialize.h"
#include "gothic.h"

PfxController::PfxController(Vob* parent, World& world, const zenkit::VParticleEffectController& ctrl, Flags flags)
  :AbstractTrigger(parent,world,ctrl,flags) {
  killWhenDone = ctrl.kill_when_done;

  if(const ParticleFx* view = Gothic::inst().loadParticleFx(ctrl.visual->name)) {
    visual = world.addPfxView(view);
    visual.setActive(true);
    visual.setLooped(true);
    visual.setObjMatrix(transform());
    }

  if(const ParticleFx* view = Gothic::inst().loadParticleFx(ctrl.pfx_name)) {
    pfxDecl  = view;
    lifeTime = view->maxLifetime();
    pfx = world.addPfxView(view);
    pfx.setActive(ctrl.initially_running);
    pfx.setLooped(!isOneShot());
    pfx.setObjMatrix(transform());
    }
  }

void PfxController::save(Serialize& fout) const {
  AbstractTrigger::save(fout);
  fout.write(killed,lifeTime,pfx.isActive());
  }

void PfxController::load(Serialize& fin) {
  AbstractTrigger::load(fin);
  bool active = false;
  fin.read(killed,lifeTime,active);
  // a one-shot effect saved as active has already played
  pfx.setActive(active && !isOneShot());

  if(killed!=std::numeric_limits<uint64_t>::max())
    enableTicks();
  }

bool PfxController::isOneShot() const {
  // emission keys without ppsIsLooping (e.g. MFX_SPAWN_CAST): the effect plays once per trigger
  return pfxDecl != nullptr && !pfxDecl->ppsIsLooping && pfxDecl->prefferedTime > 0;
  }

void PfxController::onTrigger(const TriggerEvent&) {
  if(killed<world.tickCount())
    return;
  if(isOneShot()) {
    // restart from the first emission key
    pfx = world.addPfxView(pfxDecl);
    pfx.setLooped(false);
    pfx.setObjMatrix(transform());
    }
  pfx.setActive(true);
  if(killWhenDone) {
    killed = world.tickCount() + lifeTime;
    enableTicks();
    }
  }

void PfxController::onUntrigger(const TriggerEvent&) {
  pfx.setActive(false);
  }

void PfxController::moveEvent() {
  Vob::moveEvent();
  visual.setObjMatrix(transform());
  pfx.setObjMatrix(transform());
  }

void PfxController::tick(uint64_t /*dt*/) {
  if(killed<world.tickCount()) {
    disableTicks();
    pfx.setActive(false);
    }
  }
