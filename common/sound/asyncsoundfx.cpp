#include "asyncsoundfx.h"

#include <Tempest/Log>

#include "utils/fileext.h"
#include "utils/workers.h"

#include "world/objects/sound.h"
#include "world/world.h"

AsyncSoundFx::AsyncSoundFx()
  :worker(&AsyncSoundFx::run, this) {
  }

AsyncSoundFx::~AsyncSoundFx() {
  {
    std::lock_guard lock(sync);
    stopped = true;
  }
  wake.notify_all();
  worker.join();
  }

void AsyncSoundFx::setGlobalVolume(float v) {
  sndDev.setGlobalVolume(v);
  }

bool AsyncSoundFx::preloadSound(const SoundDefinitions& definitions, std::string_view name) {
  std::vector<uint8_t> bytes;
  return loadSound(&definitions, name, bytes) != nullptr;
  }

auto AsyncSoundFx::createEffect(std::string_view name, Tempest::SoundDevice& device, bool& loop) -> Tempest::SoundEffect {
  const SoundFx* fx = nullptr;
  {
    std::lock_guard lock(cacheSync);
    const auto      it = sndFxCache.find(std::string(name));
    if(it == sndFxCache.end())
      return Tempest::SoundEffect();
    fx = &it->second;
  }
  return fx->load(device, loop);
  }

SoundFx* AsyncSoundFx::loadSound(const SoundDefinitions* definitions, std::string_view name, std::vector<uint8_t>& bytes) {
  if(name.empty())
    return nullptr;

  auto& cache = definitions != nullptr ? sndFxCache : sndWavCache;
  auto  key   = std::string(name);
  {
    std::lock_guard lock(cacheSync);
    auto            it = cache.find(key);
    if(it != cache.end())
      return &it->second;
  }

  try {
    auto snd = definitions != nullptr ? SoundFx(*definitions, name, bytes)
                                      : SoundFx(SoundFx::loadBuffer(name, bytes));
    std::lock_guard lock(cacheSync);
    auto            ret = cache.try_emplace(std::move(key), std::move(snd));
    return &ret.first->second;
    }
  catch(...) {
    Tempest::Log::e("unable to load soundfx \"", name, "\"");
    return nullptr;
    }
  }

void AsyncSoundFx::emitGlobalSound(const SoundFx* sfx) {
  if(sfx == nullptr)
    return;

  Task task;
  task.taskType = T_GlobalSound;
  task.sfx      = sfx;
  enqueue(std::move(task));
  }

void AsyncSoundFx::emitGlobalSound(const Tempest::Sound& sfx) {
  if(sfx.isEmpty())
    return;

  Task task;
  task.taskType = T_GlobalBuf;
  task.buffer.emplace(sndDev.load(sfx));
  enqueue(std::move(task));
  }

void AsyncSoundFx::addGlobalSound(Tempest::SoundEffect sound) {
  sound.play();
  for(size_t i = 0; i < sndStorage.size();) {
    if(sndStorage[i].isFinished()) {
      sndStorage[i] = std::move(sndStorage.back());
      sndStorage.pop_back();
      } else {
      ++i;
      }
    }
  sndStorage.push_back(std::move(sound));
  }

void AsyncSoundFx::emitGlobalSound(std::string_view wav) {
  if(wav.empty())
    return;

  Task task;
  task.taskType = T_GlobalBuf;
  task.name     = wav;
  enqueueLoad(std::move(task));
  }

void AsyncSoundFx::emitGlobalSound(const SoundDefinitions* definitions, std::string_view name) {
  if(name.empty() || definitions == nullptr)
    return;

  Task task;
  task.taskType    = T_GlobalSound;
  task.definitions = definitions;
  task.name        = name;
  enqueueLoad(std::move(task));
  }

Sound AsyncSoundFx::emitWorldSound(const SoundDefinitions* definitions, WorldSound::SoundType type, std::string_view s,
                                   const Tempest::Vec3& pos, float range, bool freeSlot, float volumeMul, World* immediate) {
  if(s.empty())
    return Sound();

  Task task;
  task.taskType    = T_WorldSound;
  task.definitions = definitions;
  task.name        = s;
  task.type        = type;
  task.pos         = pos;
  task.range       = range;
  task.freeSlot    = freeSlot;
  task.volumeMul   = volumeMul;
  if(immediate == nullptr) {
    enqueueLoad(std::move(task));
    return Sound();
    }

  std::vector<uint8_t> bytes;
  if(!load(task, bytes))
    return Sound();

  if(auto var = task.sfx->pickVar()) {
    return immediate->addSound(task.type, var->snd, task.pos, task.range, task.freeSlot, task.name,
                               task.volumeMul * var->vol, var->loop);
    }
  return Sound();
  }

void AsyncSoundFx::enqueue(Task task) {
  std::lock_guard lock(sync);
  taskQueue.push_back(std::move(task));
  }

void AsyncSoundFx::enqueueLoad(Task task) {
  {
    std::lock_guard lock(sync);
    loadQueue.push_back(std::move(task));
  }
  wake.notify_one();
  }

void AsyncSoundFx::tick(World* world) {
  std::unique_lock lock(sync);
  if(taskQueue.empty())
    return;

  std::list<Task> pending;
  if(world != nullptr) {
    pending.swap(taskQueue);
    } else {
    for(auto i = taskQueue.begin(); i != taskQueue.end();) {
      auto current = i++;
      if(current->taskType != T_WorldSound)
        pending.splice(pending.end(), taskQueue, current);
      }
    }
  lock.unlock();

  for(auto& task : pending) {
    switch(task.taskType) {
      case T_GlobalSound: {
        bool loop = false;
        addGlobalSound(task.sfx->load(sndDev, loop));
        break;
        }
      case T_GlobalBuf: {
        if(task.buffer) {
          addGlobalSound(std::move(*task.buffer));
          } else {
          addGlobalSound(sndDev.load(task.wav));
          }
        break;
        }
      case T_WorldSound:
        //TODO(mobile): do not hoard sounds forewer, have some memory-budget
        try {
          if(auto* var = task.sfx->pickVar()) {
            world->addSound(task.type, var->snd, task.pos, task.range, task.freeSlot,
                            task.name, task.volumeMul * var->vol, var->loop);
            }
          }
        catch(std::bad_alloc&) {
          Tempest::Log::d("Exceeding OpenAL source limit");
          }
        break;
      }
    }
  }

void AsyncSoundFx::clearLocalSounds() {
  std::lock_guard lock(sync);
  cancelWorldLoad = true;
  const auto isLocal = [](const Task& task) { return task.taskType == T_WorldSound; };
  taskQueue.remove_if(isLocal);
  loadQueue.remove_if(isLocal);
  }

bool AsyncSoundFx::load(Task& task, std::vector<uint8_t>& bytes) {
  if(task.taskType == T_GlobalBuf) {
    task.wav = SoundFx::loadBuffer(task.name, bytes);
    return !task.wav.isEmpty();
    }

  const bool wav = task.taskType == T_WorldSound && FileExt::hasExt(task.name, "WAV");
  if(!wav && task.definitions == nullptr)
    return false;

  task.sfx = loadSound(wav ? nullptr : task.definitions, task.name, bytes);
  return task.sfx != nullptr;
  }

void AsyncSoundFx::run() {
  Workers::setThreadName("Sound FX loader");

  std::vector<uint8_t> bytes;
  std::list<Task>      pending;
  std::unique_lock lock(sync);
  for(;;) {
    wake.wait(lock, [this] { return stopped || !loadQueue.empty(); });
    if(stopped)
      return;

    pending.splice(pending.end(), loadQueue, loadQueue.begin());
    auto& task      = pending.front();
    cancelWorldLoad = false;
    lock.unlock();
    bool ready = false;
    try {
      ready = load(task, bytes);
      }
    catch(...) {
      Tempest::Log::e("unable to load sound \"", task.name, "\"");
      }
    lock.lock();

    if(ready && (task.taskType != T_WorldSound || !cancelWorldLoad)) {
      taskQueue.splice(taskQueue.end(), pending);
      } else {
      pending.clear();
      }
    }
  }

