#include "gamemusic.h"
#include "gothic.h"

#include <Tempest/Sound>
#include <Tempest/Log>

#include "game/definitions/musicdefinitions.h"
#include "dmusic/mixer.h"
#include "commandline.h"
#include "resources.h"
#include "dmusic.h"

#include <future>
#include <utility>

using namespace Tempest;

static constexpr uint16_t SAMPLE_RATE = 44100;

struct GameMusic::MusicSegment {
  MusicSegment() = default;

  MusicSegment(MusicSegment&& other)
    : theme(std::move(other.theme)), pat(std::move(other.pat)), sgt(std::exchange(other.sgt, nullptr)), tags(other.tags) {
    }
  MusicSegment& operator =(MusicSegment&& other) {
    std::swap(theme, other.theme);
    std::swap(sgt, other.sgt);
    std::swap(pat, other.pat);
    std::swap(tags, other.tags);
    return *this;
    }
  ~MusicSegment() {
    if(sgt != nullptr)
      DmSegment_release(sgt);
    }

  zenkit::IMusicTheme theme;
  Dx8::PatternList    pat;
  DmSegment*          sgt  = nullptr;
  Tags                tags = {};
  };

struct GameMusic::MusicProvider : Tempest::SoundProducer {
  using Tempest::SoundProducer::SoundProducer;

  public:
    virtual void stopTheme() {
      std::lock_guard<std::recursive_mutex> guard(pendingSync);
      pendingMusic.reset();
      }

    void setEnabled(bool b) {
      if(enable == b)
        return;

      std::lock_guard<std::recursive_mutex> guard(pendingSync);
      if(b) {
        changeId.fetch_add(1);
        enable.store(true);
        } else {
        enable.store(false);
        stopTheme();
        }
      }

    bool isEnabled() const {
      return enable.load();
      }

    void playTheme(const zenkit::IMusicTheme &theme, GameMusic::Tags tags) {
      std::lock_guard<std::recursive_mutex> guard(pendingSync);
      if(pendingMusic && pendingMusic->file == theme.file && pendingMusic->vol == theme.vol && pendingTags == tags)
        return;
      changeId.fetch_add(1);

      pendingMusic = theme;
      pendingTags  = tags;
      }

  protected:
    static zenkit::MusicTransitionEffect computeTransitionEffect(Tags nextTags, Tags currTags, zenkit::MusicTransitionEffect transtype) {
      const int cur  = currTags & (Tags::Std | Tags::Fgt | Tags::Thr);
      const int next = nextTags & (Tags::Std | Tags::Fgt | Tags::Thr);

      if(next == Tags::Std) {
        if(cur == Tags::Fgt) {
          static auto ret = zenkit::MusicTransitionEffect::INTRO;
          return ret;
          }
        if(cur == Tags::Thr) {
          return zenkit::MusicTransitionEffect::GROOVE;
          }
        }
      else if(next == Tags::Fgt) {
        if(cur == Tags::Thr)
          return zenkit::MusicTransitionEffect::FILL;
        }
      else if(next == Tags::Thr) {
        if(cur == Tags::Fgt)
          return zenkit::MusicTransitionEffect::NONE;
        }

      if(transtype == zenkit::MusicTransitionEffect::UNKNOWN ||
         transtype == zenkit::MusicTransitionEffect::BREAK) {
        // note: break is default in script - idk what is wrong
        static auto ret = zenkit::MusicTransitionEffect::END;
        return ret;
        }
      return transtype;
      }

    virtual void         playSegment(MusicSegment sgt, Tags currentTags) = 0;
    virtual MusicSegment loadSegment(zenkit::IMusicTheme theme, Tags tags) = 0;

    void updateTheme() {
      pullPendingMusic();

      if(!loadFut.valid() || loadFut.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)
        return;

      try {
        auto mus  = loadFut.get();
        auto tags = mus.tags;
        playSegment(std::move(mus), currentTags);
        currentTags = tags;
        }
      catch (std::runtime_error &) {
        Log::e("unable to load sound: \"", futureMusic, "\"");
        stopTheme();
        }
      catch (std::bad_alloc &) {
        Log::e("out of memory for sound: \"", futureMusic, "\"");
        stopTheme();
        }

      futureMusic.clear();
      }

    void destroyLoader() {
      try {
        loadFut = {};
        }
      catch(...) {
        }
      }

  private:
    void pullPendingMusic() {
      if(changeId.load(std::memory_order_relaxed)==currentChgId)
        return;

      std::future<MusicSegment> prevFut;
      std::lock_guard<std::recursive_mutex> guard(pendingSync);
      currentChgId = changeId.load();
      if(!pendingMusic)
        return;

      auto theme = this->pendingMusic.value();
      auto tags  = this->pendingTags;

      if(theme.file.empty()) {
        stopTheme();
        return;
        }

      prevFut     = std::move(loadFut);
      futureMusic = theme.file;
      loadFut     = std::async(std::launch::async, [this, t = std::move(theme), tags]() {
        return this->loadSegment(t, tags);
        });
      }

    std::atomic_bool     enable{true};
    std::atomic_uint32_t changeId  = {};

    std::recursive_mutex               pendingSync;
    Tags                               pendingTags = Tags::Day;
    std::optional<zenkit::IMusicTheme> pendingMusic;

    uint32_t                           currentChgId = {};
    Tags                               currentTags = Tags::Day;
    std::future<MusicSegment>          loadFut;
    std::string                        futureMusic;
    };

struct GameMusic::OpenGothicMusicProvider : GameMusic::MusicProvider {
  using GameMusic::MusicProvider::MusicProvider;

  ~OpenGothicMusicProvider(){
    destroyLoader();
    }

  void renderSound(int16_t *out, size_t n) override {
    if(!isEnabled()) {
      std::memset(out, 0, n * sizeof(out[0]) * 2);
      return;
      }
    updateTheme();
    mix.mix(out, n);
    }

  MusicSegment loadSegment(zenkit::IMusicTheme theme, Tags tags) override {
    MusicSegment ret = {};
    ret.theme = std::move(theme);
    ret.pat   = Resources::loadDxMusic(ret.theme.file.c_str());
    ret.tags  = tags;
    return ret;
    }

  void playSegment(MusicSegment sgt, Tags currentTags) override {
    Dx8::Music m;
    m.addPattern(sgt.pat);
    m.setVolume(sgt.theme.vol);

    auto effect = computeTransitionEffect(sgt.tags, currentTags, sgt.theme.transtype);
    Dx8::DMUS_EMBELLISHT_TYPES em = computeEmbellishment(effect);
    mix.setMusic(m, em);
    }

  void stopTheme() override {
    GameMusic::MusicProvider::stopTheme();
    }

  static Dx8::DMUS_EMBELLISHT_TYPES computeEmbellishment(zenkit::MusicTransitionEffect ef) {
    switch (ef) {
      case zenkit::MusicTransitionEffect::UNKNOWN:
      case zenkit::MusicTransitionEffect::NONE:
        return Dx8::DMUS_EMBELLISHT_NORMAL;
      case zenkit::MusicTransitionEffect::GROOVE:
        return Dx8::DMUS_EMBELLISHT_NORMAL;
      case zenkit::MusicTransitionEffect::FILL:
        return Dx8::DMUS_EMBELLISHT_FILL;
      case zenkit::MusicTransitionEffect::BREAK:
        return Dx8::DMUS_EMBELLISHT_BREAK;
      case zenkit::MusicTransitionEffect::INTRO:
        return Dx8::DMUS_EMBELLISHT_INTRO;
      case zenkit::MusicTransitionEffect::END:
      case zenkit::MusicTransitionEffect::END_AND_INTO:
        return Dx8::DMUS_EMBELLISHT_END;
      }
    return Dx8::DMUS_EMBELLISHT_NORMAL;
    }

  private:
    Dx8::Mixer mix;
  };

static std::pair<DmTiming, DmEmbellishmentType> computeEmbellishmentAndTiming(const zenkit::MusicTransitionEffect effect, const zenkit::MusicTransitionType type) {
  DmEmbellishmentType embellishment = DmEmbellishment_NONE;
  switch (effect) {
    case zenkit::MusicTransitionEffect::UNKNOWN:
    case zenkit::MusicTransitionEffect::NONE:
      embellishment = DmEmbellishment_NONE;
      break;
    case zenkit::MusicTransitionEffect::GROOVE:
      embellishment = DmEmbellishment_GROOVE;
      break;
    case zenkit::MusicTransitionEffect::FILL:
      embellishment = DmEmbellishment_FILL;
      break;
    case zenkit::MusicTransitionEffect::BREAK:
      embellishment = DmEmbellishment_BREAK;
      break;
    case zenkit::MusicTransitionEffect::INTRO:
      embellishment = DmEmbellishment_INTRO;
      break;
    case zenkit::MusicTransitionEffect::END:
      embellishment = DmEmbellishment_END;
      break;
    case zenkit::MusicTransitionEffect::END_AND_INTO:
      embellishment = DmEmbellishment_END_AND_INTRO;
      break;
    }

  DmTiming timing = DmTiming_MEASURE;
  switch (type) {
    case zenkit::MusicTransitionType::UNKNOWN:
    case zenkit::MusicTransitionType::MEASURE:
      timing = DmTiming_MEASURE;
      break;
    case zenkit::MusicTransitionType::IMMEDIATE:
      timing = DmTiming_INSTANT;
      break;
    case zenkit::MusicTransitionType::BEAT:
      timing = DmTiming_BEAT;
      break;
    }

  return std::make_pair(timing, embellishment);
  }

struct GameMusic::GothicKitMusicProvider : GameMusic::MusicProvider {
  GothicKitMusicProvider(uint16_t rate, uint16_t channels) : GameMusic::MusicProvider(rate, channels) {
    /*
    Dm_setRandomNumberGenerator([](void*) -> uint32_t {
      static uint32_t seq = 0xFFFFFFFF;
      seq++;
      return seq;
      }, nullptr);
    */

    DmResult rv = DmPerformance_create(&performance, rate);
    if(rv != DmResult_SUCCESS) {
      Log::e("Unable to create DmPerformance object. Out of memory?");
      }
    }

  ~GothicKitMusicProvider() override {
    destroyLoader();
    DmPerformance_release(performance);
    }

  void renderSound(int16_t *out, size_t n) override {
    if(!isEnabled()) {
      std::memset(out, 0, n * sizeof(out[0]) * 2);
      return;
      }
    updateTheme();
    DmPerformance_renderPcm(performance, out, n * 2, DmRenderOptions(DmRender_SHORT | DmRender_STEREO));
    }

  MusicSegment loadSegment(zenkit::IMusicTheme theme, Tags tags) override {
    MusicSegment ret = {};
    ret.theme = std::move(theme);
    ret.sgt   = Resources::loadMusicSegment(ret.theme.file.c_str());
    ret.tags  = tags;
    return ret;
    }

  void playSegment(MusicSegment sgt, Tags currentTags) override {
    auto effect = computeTransitionEffect(sgt.tags, currentTags, sgt.theme.transtype);
    auto [timing, embellishment] = computeEmbellishmentAndTiming(effect, sgt.theme.transsubtype);
    DmResult rv = DmPerformance_playTransition(performance, sgt.sgt, embellishment, timing);
    if(rv != DmResult_SUCCESS) {
      Log::e("Failed to play theme: ", sgt.theme.file);
      stopTheme();
      }
    DmPerformance_setVolume(performance, sgt.theme.vol);
    }

  void stopTheme() override {
    GameMusic::MusicProvider::stopTheme();
    DmPerformance_playTransition(performance, nullptr, DmEmbellishment_NONE, DmTiming_INSTANT);
    }

  DmEmbellishmentType computeEmbellishment(Tags nextTags, Tags currTags, zenkit::MusicTransitionEffect transtype) const {
    const int cur  = currTags & (Tags::Std | Tags::Fgt | Tags::Thr);
    const int next = nextTags & (Tags::Std | Tags::Fgt | Tags::Thr);

    DmEmbellishmentType embellishment = DmEmbellishment_NONE;
    switch (transtype) {
      case zenkit::MusicTransitionEffect::UNKNOWN:
      case zenkit::MusicTransitionEffect::NONE:
        embellishment = DmEmbellishment_NONE;
        break;
      case zenkit::MusicTransitionEffect::GROOVE:
        embellishment = DmEmbellishment_GROOVE;
        break;
      case zenkit::MusicTransitionEffect::FILL:
        embellishment = DmEmbellishment_FILL;
        break;
      case zenkit::MusicTransitionEffect::BREAK:
        embellishment = DmEmbellishment_BREAK;
        break;
      case zenkit::MusicTransitionEffect::INTRO:
        embellishment = DmEmbellishment_INTRO;
        break;
      case zenkit::MusicTransitionEffect::END:
        embellishment = DmEmbellishment_END;
        break;
      case zenkit::MusicTransitionEffect::END_AND_INTO:
        embellishment = DmEmbellishment_END_AND_INTRO;
        break;
      }

    if(next == Tags::Std) {
      if(cur != Tags::Std)
        embellishment = DmEmbellishmentType::DmEmbellishment_BREAK;
      }
    else if(next == Tags::Fgt) {
      if(cur == Tags::Thr)
        embellishment = DmEmbellishmentType::DmEmbellishment_FILL;
      }
    else if(next == Tags::Thr) {
      if(cur == Tags::Fgt)
        embellishment = DmEmbellishmentType::DmEmbellishment_NONE;
      }

    return embellishment;
    }

  private:
    DmPerformance* performance = nullptr;
  };

static constexpr int PROVIDER_UNINITIALIZED = -1;
static constexpr int PROVIDER_OPENGOTHIC = 0;
// static constexpr int PROVIDER_GOTHICKIT = 1;

GameMusic *GameMusic::instance = nullptr;

GameMusic::GameMusic() {
  instance = this;
  provider = PROVIDER_UNINITIALIZED;

  Gothic::inst().onSettingsChanged.bind(this, &GameMusic::setupSettings);
  setupSettings();
  }

GameMusic::~GameMusic() {
  sound = SoundEffect();
  instance = nullptr;
  Gothic::inst().onSettingsChanged.ubind(this, &GameMusic::setupSettings);
  }

GameMusic &GameMusic::inst() {
  return *instance;
  }

GameMusic::Tags GameMusic::mkTags(GameMusic::Tags daytime, GameMusic::Tags mode) {
  return Tags(daytime | mode);
  }

void GameMusic::setEnabled(bool e) {
  impl->setEnabled(e);
  }

bool GameMusic::isEnabled() const {
  return impl->isEnabled();
  }

void GameMusic::setMusic(GameMusic::Music m) {
  const char *clsTheme = "";
  switch (m) {
    case GameMusic::SysLoading:
      clsTheme = "SYS_Loading";
      break;
    }
  if(auto theme = Gothic::musicDef()[clsTheme])
    setMusic(*theme, GameMusic::mkTags(GameMusic::Std, GameMusic::Day));
  }

void GameMusic::setMusic(const zenkit::IMusicTheme &theme, Tags tags) {
  currentMusic.theme = theme;
  currentMusic.tags  = tags;
  impl->playTheme(currentMusic.theme, currentMusic.tags);
  }

void GameMusic::stopMusic() {
  setEnabled(false);
  }

void GameMusic::setupSettings() {
  const bool  musicEnabled  = Gothic::settingsGetI("SOUND",    "musicEnabled")!=0 && !CommandLine::inst().isMusicDisabled();
  const float musicVolume   = Gothic::settingsGetF("SOUND",    "musicVolume");
  const int   providerIndex = Gothic::settingsGetI("INTERNAL", "soundProviderIndex");

  if(providerIndex != provider || musicEnabled!=isEnabled()) {
    Log::i("Switching music provider to ", providerIndex == PROVIDER_OPENGOTHIC ? "'OpenGothic'" : "'GothicKit'");
    sound = SoundEffect();

    std::unique_ptr<MusicProvider> p;
    if(providerIndex == PROVIDER_OPENGOTHIC) {
      p = std::make_unique<OpenGothicMusicProvider>(SAMPLE_RATE, 2);
      } else {
      p = std::make_unique<GothicKitMusicProvider>(SAMPLE_RATE, 2);
      }

    provider = providerIndex;
    impl = p.get();
    impl->playTheme(currentMusic.theme, currentMusic.tags);

    sound = device.load(std::move(p));
    sound.play();
    }

  setEnabled(musicEnabled);
  sound.setVolume(musicVolume);
  }
