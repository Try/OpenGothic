#pragma once

#include <condition_variable>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>

#include <Tempest/Point>
#include <Tempest/SoundDevice>

#include "world/worldsound.h"
#include "soundfx.h"

class GameSession;

class AsyncSoundFx final {
  public:
    explicit AsyncSoundFx();
    ~AsyncSoundFx();

    void setGlobalVolume(float v);

    bool preloadSound(const SoundDefinitions& definitions, std::string_view name);
    auto createEffect(std::string_view name, Tempest::SoundDevice& device, bool& loop) -> Tempest::SoundEffect;

    void emitGlobalSound(const SoundFx*        sfx);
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
      T_GlobalBuf,
      T_WorldSound,
      };

    struct Task {
      TaskType                            taskType    = T_GlobalSound;
      const SoundFx*                      sfx         = nullptr;
      std::optional<Tempest::SoundEffect> buffer;
      Tempest::Sound                      wav;
      const SoundDefinitions*             definitions = nullptr;

      WorldSound::SoundType type = WorldSound::T_Regular;
      std::string           name;
      Tempest::Vec3         pos;
      float                 range     = 0.f;
      bool                  freeSlot  = false;
      float                 volumeMul = 1.f;
      };

    void     enqueue(Task task);
    void     enqueueLoad(Task task);
    SoundFx* loadSound(const SoundDefinitions* definitions, std::string_view name, std::vector<uint8_t>& bytes);
    void     addGlobalSound(Tempest::SoundEffect sound);

    bool     load(Task& task, std::vector<uint8_t>& bytes);
    void     run();

    Tempest::SoundDevice              sndDev;
    std::vector<Tempest::SoundEffect> sndStorage;

    std::mutex                               cacheSync;
    std::unordered_map<std::string, SoundFx> sndFxCache;
    std::unordered_map<std::string, SoundFx> sndWavCache;

    std::mutex              sync;
    std::condition_variable wake;
    std::list<Task>         taskQueue;
    std::list<Task>         loadQueue;
    bool                    cancelWorldLoad = false;
    bool                    stopped         = false;
    std::thread             worker;
    };
