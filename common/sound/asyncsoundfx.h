#pragma once

#include <condition_variable>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <Tempest/Point>
#include <Tempest/SoundDevice>

#include "world/worldsound.h"
#include "soundfx.h"

class AsyncSoundFx final {
  public:
    explicit AsyncSoundFx();
    ~AsyncSoundFx();

    void setGlobalVolume(float v);

    void emitGlobalSound(const Tempest::Sound& sfx);
    void emitGlobalSound(std::string_view      wav);
    void emitGlobalSound(const SoundDefinitions* definitions, std::string_view name);

    Sound emitWorldSound(const SoundDefinitions* definitions, WorldSound::SoundType type, std::string_view s,
                         const Tempest::Vec3& pos, float range, bool freeSlot, float volumeMul, World* immediate);

    void tick(World* world);
    void clearLocalSounds();

  private:
    enum TaskType : uint32_t {
      T_GlobalSound,
      T_WorldSound,
      };

    struct Task {
      TaskType                            taskType    = T_GlobalSound;
      std::optional<Tempest::SoundEffect> buffer;
      Tempest::Sound                      wav;
      const SoundDefinitions*             definitions = nullptr;

      WorldSound::SoundType type = WorldSound::T_Regular;
      std::string           name;
      Tempest::Vec3         pos;
      float                 range     = 0.f;
      bool                  freeSlot  = false;
      float                 volumeMul = 1.f;
      bool                  loop      = false;
      };

    struct CachedWav {
      Tempest::Sound sound;
      size_t         size    = 0;
      uint64_t       lastUse = 0;
      };

    void           enqueue(Task task);
    void           enqueueLoad(Task task);
    const SoundFx* soundFx(const SoundDefinitions& definitions, std::string_view name);
    auto           loadWav(std::string_view name) -> Tempest::Sound;
    void           drainWaveCache(size_t room);
    void           addGlobalSound(Tempest::SoundEffect sound);

    bool           loadVariant(Task& task, const SoundFx& fx);
    bool           load(Task& task);
    void           run();

    Tempest::SoundDevice              sndDev;
    std::vector<Tempest::SoundEffect> sndStorage;

    std::mutex                               cacheSync;
    std::unordered_map<std::string, SoundFx> sndFxCache;

    std::mutex                                 syncCache;
    std::unordered_map<std::string, CachedWav> sndWavCache;
    size_t                                     cachedWavBytes = 0;
    uint64_t                                   wavCacheUse    = 0;

    std::mutex              sync;
    std::condition_variable wake;
    std::list<Task>         taskQueue;
    std::list<Task>         loadQueue;
    bool                    cancelWorldLoad = false;
    bool                    stopped         = false;
    std::thread             worker;

    static const size_t maxCachedBytes;
    };
