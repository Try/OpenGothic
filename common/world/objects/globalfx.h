#pragma once

#include <memory>
#include "game/globaleffects.h"

class Serialize;

class GlobalFx {
  public:
    GlobalFx();
    GlobalFx(GlobalFx&& other);
    GlobalFx& operator = (GlobalFx&& other);
    ~GlobalFx();

    uint64_t effectPrefferedTime() const;

    void     save(Serialize& fout) const;
    void     load(Serialize& fin);

  private:
    GlobalFx(const std::shared_ptr<GlobalEffects::Effect>& h);
    std::shared_ptr<GlobalEffects::Effect> h;
  friend class GlobalEffects;
  };

