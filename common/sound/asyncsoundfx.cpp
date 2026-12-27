#include "asyncsoundfx.h"

#include <Tempest/Log>
#include <Tempest/MemReader>
#include <algorithm>
#include <cctype>
#include <random>

#include "resources.h"
#include "utils/fileext.h"
#include "utils/workers.h"

#include "world/objects/sound.h"
#include "world/world.h"

const size_t AsyncSoundFx::maxCachedBytes = 8 * 1024 * 1024;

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

const SoundFx* AsyncSoundFx::soundFx(const SoundDefinitions& definitions, std::string_view name) {
  if(name.empty())
    return nullptr;

  std::lock_guard lock(cacheSync);
  return &sndFxCache.try_emplace(std::string(name), definitions, name).first->second;
  }

auto AsyncSoundFx::loadWav(std::string_view name) -> Tempest::Sound {
  try {
    std::string key(name);
    for(auto& ch : key)
      ch = char(std::toupper(static_cast<unsigned char>(ch)));

    std::lock_guard guard(syncCache);

    auto at = sndWavCache.find(key);
    if(at != sndWavCache.end()) {
      at->second.lastUse = ++wavCacheUse;
      return at->second.sound;
      }

    std::vector<uint8_t> data;
    if(!Resources::getFileData(name, data))
      return Tempest::Sound();

    Tempest::MemReader rd(data);
    Tempest::Sound     sound(rd);
    const size_t       size = sound.byteSize();
    if(sound.isEmpty() || size > maxCachedBytes)
      return sound;

    drainWaveCache(size);
    sndWavCache.emplace(std::move(key), CachedWav{sound, size, ++wavCacheUse});
    cachedWavBytes += size;
    return sound;
    }
  catch(...) {
    Tempest::Log::e("unable to load sound \"", name, "\"");
    return Tempest::Sound();
    }
  }

void AsyncSoundFx::drainWaveCache(size_t room) {
  while(cachedWavBytes + room > maxCachedBytes && !sndWavCache.empty()) {
    auto oldest = std::min_element(sndWavCache.begin(), sndWavCache.end(), [](const auto& a, const auto& b) {
      return a.second.lastUse < b.second.lastUse;
      });
    cachedWavBytes -= oldest->second.size;
    sndWavCache.erase(oldest);
    }
  }

void AsyncSoundFx::emitGlobalSound(const Tempest::Sound& sfx) {
  if(sfx.isEmpty())
    return;

  Task task;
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
  task.name = wav;
  enqueueLoad(std::move(task));
  }

void AsyncSoundFx::emitGlobalSound(const SoundDefinitions* definitions, std::string_view name) {
  if(name.empty() || definitions == nullptr)
    return;

  Task task;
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

  if(!load(task))
    return Sound();

  return immediate->addSound(task.type, task.wav, task.pos, task.range, task.freeSlot, task.name, task.volumeMul,
                             task.loop);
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
      case T_GlobalSound:
        if(task.buffer) {
          addGlobalSound(std::move(*task.buffer));
          } else {
          auto effect = sndDev.load(task.wav);
          effect.setVolume(task.volumeMul);
          addGlobalSound(std::move(effect));
          }
        break;
      case T_WorldSound:
        try {
          world->addSound(task.type, task.wav, task.pos, task.range, task.freeSlot, task.name, task.volumeMul, task.loop);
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

bool AsyncSoundFx::loadVariant(Task& task, const SoundFx& fx) {
  const auto& variants = fx.variants();
  if(variants.empty())
    return false;

  thread_local std::minstd_rand random(std::random_device{}());
  const size_t first = std::uniform_int_distribution<size_t>(0, variants.size() - 1)(random);
  for(size_t i = 0; i < variants.size(); ++i) {
    const auto& var = variants[(first + i) % variants.size()];
    task.wav        = loadWav(var.file);
    if(task.wav.isEmpty())
      continue;
    task.volumeMul *= var.vol;
    task.loop = var.loop;
    return true;
    }
  return false;
  }

bool AsyncSoundFx::load(Task& task) {
  if((task.taskType == T_GlobalSound && task.definitions == nullptr) ||
     (task.taskType == T_WorldSound && task.type != WorldSound::T_Vob && FileExt::hasExt(task.name, "WAV"))) {
    task.wav = loadWav(task.name);
    return !task.wav.isEmpty();
    }

  if(task.definitions == nullptr)
    return false;

  auto* fx = soundFx(*task.definitions, task.name);
  return fx != nullptr && loadVariant(task, *fx);
  }

void AsyncSoundFx::run() {
  Workers::setThreadName("Sound FX loader");

  std::list<Task>  pending;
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
      ready = load(task);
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

