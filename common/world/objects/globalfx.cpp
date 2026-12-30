#include "globalfx.h"

#include "game/serialize.h"

GlobalFx::GlobalFx() {
  }

GlobalFx::GlobalFx(const std::shared_ptr<GlobalEffects::Effect>& h)
  :h(h) {
  }

GlobalFx::GlobalFx(GlobalFx&& other)
  :h(other.h) {
  other.h = nullptr;
  }

GlobalFx& GlobalFx::operator =(GlobalFx&& other) {
  std::swap(h,other.h);
  return *this;
  }

GlobalFx::~GlobalFx() {
  if(h!=nullptr)
    h->stop();
  }

uint64_t GlobalFx::effectPrefferedTime() const {
  if(h==nullptr)
    return 0;
  uint64_t ret = h->timeLen;
  if(ret==uint64_t(-1))
    return h->timeLoop;
  return ret;
  }

void GlobalFx::save(Serialize& fout) const {
  uint64_t timeStart = h==nullptr ? 0 : h->timeStart;
  uint64_t timeUntil = h==nullptr ? 0 : h->timeUntil;
  fout.write(timeStart,timeUntil);
  }

void GlobalFx::load(Serialize& fin) {
  uint64_t timeStart = 0, timeUntil = 0;
  fin.read(timeStart,timeUntil);
  if(h==nullptr)
    return;
  h->timeStart = timeStart;
  h->timeUntil = timeUntil;
  }
