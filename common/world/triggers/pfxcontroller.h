#pragma once

#include "abstracttrigger.h"
#include "world/objects/pfxemitter.h"

class World;
class ParticleFx;

class PfxController : public AbstractTrigger {
  public:
    PfxController(Vob* parent, World& world, const zenkit::VParticleEffectController& data, Flags flags);

    void save(Serialize &fout) const override;
    void load(Serialize &fin) override;

  private:
    void onTrigger(const TriggerEvent& evt) override;
    void onUntrigger(const TriggerEvent& evt) override;
    void moveEvent() override;
    void tick(uint64_t dt) override;
    bool isOneShot() const;

    PfxEmitter        visual;
    PfxEmitter        pfx;
    const ParticleFx* pfxDecl  = nullptr;
    uint64_t          killed   = std::numeric_limits<uint64_t>::max();
    uint64_t          lifeTime = 0;
    bool              killWhenDone;
  };
