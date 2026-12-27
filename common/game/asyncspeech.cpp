#include "asyncspeech.h"

#include <Tempest/Log>
#include <Tempest/MemReader>

#include <algorithm>
#include <zenkit/CutsceneLibrary.hh>

#include "resources.h"
#include "utils/string_frm.h"
#include "utils/workers.h"

static Tempest::Sound loadSpeech(std::string_view id, std::vector<uint8_t>& bytes) {
  if(!Resources::getFileData(string_frm(id,".WAV"),bytes))
    return {};

  Tempest::MemReader reader(bytes.data(),bytes.size());
  return Tempest::Sound(reader);
  }

AsyncSpeech::AsyncSpeech(const zenkit::CutsceneLibrary& dialogs) : dialogs(dialogs), worker(&AsyncSpeech::run,this) {
  }

AsyncSpeech::~AsyncSpeech() {
  {
    std::lock_guard lock(sync);
    stopped = true;
    }
  wake.notify_one();
  worker.join();
  }

auto AsyncSpeech::messageSound(std::string_view id, bool sync) const -> std::shared_ptr<const Tempest::Sound> {
  std::unique_lock lock(this->sync);

  auto it = std::find_if(entries.begin(),entries.end(),[id](const auto& e) { return e->id==id; });
  std::shared_ptr<Entry> entry;
  if(it!=entries.end()) {
    entry = *it;
    } else {
    if(entries.size()>=64) {
      auto oldest = std::find_if(entries.begin(),entries.end(),[](const auto& e) { return bool(e->sound); });
      if(oldest!=entries.end()) {
        entries.erase(oldest);
        } else if(!sync) {
        return {};
        }
      }
    entry = std::make_shared<Entry>();
    entry->id = id;
    entries.push_back(entry);
    if(!sync) {
      wake.notify_all();
      return {};
      }
    }

  if(sync && entry->loading)
    wake.wait(lock,[&] { return bool(entry->sound); });

  if(entry->sound) {
    entry->lastUse = gameTime;
    return entry->sound;
    }
  if(!sync)
    return {};

  entry->loading = true;
  lock.unlock();

  std::vector<uint8_t> bytes;
  return load(*entry,bytes);
  }

uint32_t AsyncSpeech::messageTimeCached(std::string_view id) const {
  {
    std::lock_guard lock(sync);
    auto it = durations.find(std::string(id));
    if(it != durations.end() && it->second > 0)
      return it->second;
  }
  return messageTextTime(messageByName(id));
  }

std::string_view AsyncSpeech::messageByName(std::string_view id) const {
  auto block = dialogs.block_by_name(id);
  auto msg   = block ? block->get_message() : nullptr;
  return msg ? std::string_view(msg->text) : std::string_view("");
  }

uint32_t AsyncSpeech::messageTime(std::string_view id) const {
  {
    std::lock_guard lock(sync);
    auto it = durations.find(std::string(id));
    if(it != durations.end() && it->second > 0)
      return it->second;
  }

  const auto duration = uint32_t(messageSound(id,true)->timeLength());
  return duration>0 ? duration : messageTextTime(messageByName(id));
  }

uint32_t AsyncSpeech::messageTextTime(std::string_view text) const {
  const auto time = uint32_t(float(text.length())*viewTimePerChar);
  return std::min(time,16000u);
  }

void AsyncSpeech::tick(uint64_t now) {
  std::lock_guard lock(sync);
  gameTime = now;
  std::erase_if(entries,[now](const auto& e) {
    return e->sound && now-e->lastUse>=100;
    });
  }

auto AsyncSpeech::load(Entry& entry, std::vector<uint8_t>& bytes) const -> std::shared_ptr<const Tempest::Sound> {
  Tempest::Sound sound;
  try {
    sound = loadSpeech(entry.id,bytes);
    }
  catch(...) {
    Tempest::Log::e("unable to load speech \"",entry.id,"\"");
    }
  auto ready = std::make_shared<Tempest::Sound>(std::move(sound));

  {
    std::lock_guard lock(sync);
    durations.try_emplace(entry.id,uint32_t(ready->timeLength()));
    entry.sound   = ready;
    entry.lastUse = gameTime;
    entry.loading = false;
    if(entries.size()>64) {
      auto oldest = std::find_if(entries.begin(),entries.end(),[](const auto& e) { return bool(e->sound); });
      entries.erase(oldest);
      }
    }
  wake.notify_all();
  return ready;
  }

void AsyncSpeech::run() {
  Workers::setThreadName("Speech loader");
  std::vector<uint8_t> bytes;
  while(true) {
    std::unique_lock lock(sync);
    auto it = entries.end();
    wake.wait(lock,[&] {
      it = std::find_if(entries.begin(),entries.end(),[](const auto& e) { return !e->sound && !e->loading; });
      return stopped || it!=entries.end();
      });
    if(stopped)
      return;

    auto entry = *it;
    entry->loading = true;
    lock.unlock();
    load(*entry,bytes);
    }
  }
