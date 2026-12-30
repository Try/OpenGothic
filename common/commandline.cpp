#include "commandline.h"

#include <Tempest/Log>
#include <Tempest/TextCodec>
#include <string_view>
#include <cassert>

#if defined(__APPLE__)
#include <filesystem>
#endif

#ifdef __WINDOWS__
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#endif

#include <algorithm>
#include <cctype>
#include <charconv>

#include "utils/installdetect.h"
#include "utils/fileutil.h"
#include "utils/string_frm.h"

using namespace Tempest;
using namespace FileUtil;

static CommandLine* instance = nullptr;

static const char16_t* toString(ScriptLang lang) {
  switch(lang) {
    case ScriptLang::EN: return u"Scripts_EN";
    case ScriptLang::DE: return u"Scripts_DE";
    case ScriptLang::PL: return u"Scripts_PL";
    case ScriptLang::RU: return u"Scripts_RU";
    case ScriptLang::FR: return u"Scripts_FR";
    case ScriptLang::ES: return u"Scripts_ES";
    case ScriptLang::IT: return u"Scripts_IT";
    case ScriptLang::CZ: return u"Scripts_CZ";
    case ScriptLang::NONE:
      break;
    }
  return u"Scripts";
  }

static std::u16string u16Argv(const char** argv, int i) {
#ifdef __WINDOWS__
  // argv is in the system code page, the wide command line is not
  int     wargc = 0;
  LPWSTR* wargv = nullptr;
  try {
    wargv = CommandLineToArgvW(GetCommandLineW(),&wargc);
    std::u16string ret;
    if(wargv!=nullptr && i<wargc)
      ret = std::u16string(reinterpret_cast<const char16_t*>(wargv[i]));
    LocalFree(wargv);
    return ret;
    }
  catch(...) {
    if(wargv!=nullptr)
      LocalFree(wargv);
    throw;
    }
#else
  return TextCodec::toUtf16(argv[i]);
#endif
  }

struct CommandLine::Args {
  Args(int argc, const char** argv):argc(argc), argv(argv) {
    for(int i = 1; i < argc; ++i) {
      if(isHelp(argv[i])) {
        descriptions = true;
        break;
        }
      }
    }

  const int          argc;
  const char** const argv;
  int                current      = 1;
  int                previous     = 0;
  bool               descriptions = false;

  static bool isHelp(std::string_view arg) {
    return arg == "-h" || arg == "-help";
    }

  void skipHelp() {
    while(current < argc && isHelp(argv[current]))
      ++current;
    }

  void describe(std::string_view name, std::string_view description) const {
    const std::string_view padding = "                  ";
    Log::i("  ", name, padding.substr(std::min(name.size(), padding.size())), " ", description);
    }

  bool next() {
    if(descriptions && previous == 0) {
      previous = current;
      Log::i("Usage: ", argv[0], " [options]");
      describe("-h, -help", "Show command-line help and continue startup");
      return true;
      }
    if(!descriptions && previous == current && current < argc)
      Log::i("unrecognized commandline option: \"", argv[current++], "\"");
    descriptions = false;
    skipHelp();
    previous = current;
    return current < argc;
    }

  bool match(std::string_view name, std::string_view description, std::string_view suffix = {}) {
    if(descriptions) {
      describe(string_frm(name, suffix), description);
      return false;
      }
    if(current >= argc || name != argv[current])
      return false;
    ++current;
    skipHelp();
    return true;
    }

  template <class T>
  void flag(std::string_view name, T& ret, std::string_view description, T value = true) {
    if(match(name, description))
      ret = value;
    }

  bool value(std::string_view name, std::string_view description, std::string_view suffix) {
    if(!match(name, description, suffix))
      return false;
    if(current < argc)
      return true;
    Log::i("missing value for ", name, " (", description, ")");
    return false;
    }

  bool parameter(std::string_view name, bool& ret, std::string_view description) {
    if(!value(name, description, " <bool>"))
      return false;
    const std::string_view v = argv[current++];
    ret                      = v != "0" && v != "false";
    return true;
    }

  template <class T>
  void parameter(std::string_view name, T& ret, std::string_view description, int count = int(T::Count)) {
    if(!value(name, description, " <number>"))
      return;
    const std::string_view v = argv[current++];
    try {
      const int n = v == "false" ? 0 : std::stoi(std::string(v));
      ret         = T(std::clamp(n, 0, count - 1));
      }
    catch(const std::exception&) {
      Log::i("failed to read ", name, ": \"", v, "\" (", description, ")");
      }
    }

  bool parameter(std::string_view name, std::string& ret, std::string_view description) {
    if(!value(name, description, " <value>"))
      return false;
    ret = argv[current++];
    return true;
    }

  void parameter(std::string_view name, std::u16string& ret, std::string_view description) {
    if(value(name, description, " <path>"))
      ret = u16Argv(argv, current++);
    }

  void parameter(std::string_view name, Benchmark& ret, std::string_view description) {
    if(!match(name, description, " [ci]"))
      return;
    ret = Benchmark::Normal;
    if(current < argc && argv[current][0] != '-') {
      if(std::string_view(argv[current++]) == "ci")
        ret = Benchmark::CiTooling;
      }
    }

  void save(std::string_view name, std::string& ret, std::string_view description) {
    if(parameter(name, ret, description))
      ret = string_frm("save_slot_", ret == "q" ? "0" : ret.c_str(), ".sav");
    }

  void prefix(std::string_view name, std::string_view& ret, std::string_view description) {
    if(descriptions) {
      describe(string_frm(name, "<mod.ini>"), description);
      return;
      }
    if(current >= argc || !std::string_view(argv[current]).starts_with(name))
      return;
    if(!ret.empty())
      Log::e(name, " specified twice (", description, ")");
    ret = std::string_view(argv[current++]).substr(name.size());
    }

  // arguments of original game: '-name' or '-name:value', case-insensitive
  bool vanilla(std::string_view name, std::string_view& ret, std::string_view description, std::string_view suffix = {}) {
    if(descriptions) {
      describe(string_frm(name, suffix), description);
      return false;
      }
    if(current >= argc)
      return false;
    const std::string_view arg = argv[current];
    const size_t           sep = arg.find(':');
    const auto             eq  = [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); };
    if(!std::ranges::equal(arg.substr(0, sep), name, eq))
      return false;
    ret = sep != std::string_view::npos ? arg.substr(sep + 1) : std::string_view();
    ++current;
    return true;
    }

  void vanilla(std::string_view name, bool& ret, std::string_view description) {
    std::string_view v;
    if(vanilla(name, v, description))
      ret = true;
    }

  void world(std::string_view name, std::string& ret, std::string_view description) {
    std::string_view v;
    if(vanilla(name, v, description, ":<world.zen>"))
      ret = v.substr(v.find_last_of("\\/") + 1);
    }

  void player(std::string_view name, std::string& ret, std::string_view description) {
    std::string_view v;
    if(vanilla(name, v, description, ":<instance>"))
      ret = v;
    }

  void time(std::string_view name, gtime& ret, std::string_view description) {
    std::string_view v;
    if(!vanilla(name, v, description, ":<hh>:<mm>"))
      return;
    int32_t    hour = 0, min = 0;
    const auto end  = v.data() + v.size();
    const auto h    = std::from_chars(v.data(), end, hour);
    const bool sep  = h.ec == std::errc() && h.ptr != end && *h.ptr == ':';
    const auto m    = std::from_chars(sep ? h.ptr + 1 : end, end, min);
    if(m.ec != std::errc() || m.ptr != end || hour < 0 || hour > 23 || min < 0 || min > 59) {
      Log::e("failed to read ", name, ": \"", v, "\" (", description, ")");
      return;
      }
    ret = gtime(hour, min);
    }

  void shadow(std::string_view name, ShadowMethod method, ShadowMethod& enable, ShadowMethod& disable,
              std::string_view description) {
    bool enabled = false;
    if(!parameter(name, enabled, description))
      return;
    enable  = enabled ? enable | method : enable & ~method;
    disable = enabled ? disable & ~method : disable | method;
    }
  };

CommandLine::CommandLine(int argc, const char** argv) {
  instance = this;
  if(argc < 1)
    return;

  std::string_view mod;
  Args             args(argc, argv);
  while(args.next()) {
    args.flag("-devmode",    devmode,   "Enable Marvin mode at startup");
    args.flag("-window",     isWindow,  "Run in windowed debugging mode");
    args.flag("-nomenu",     noMenu,    "Skip the main menu");
    args.flag("-g1",         forceG1,   "Assume a Gothic 1 installation");
    args.flag("-g2c",        forceG2,   "Assume a Gothic 2 Classic installation");
    args.flag("-g2",         forceG2NR, "Assume a Gothic 2 Night of the Raven installation");
    args.flag("-validation", isDebug,   "Enable graphics API validation layers");
    args.flag("-v",          isDebug,   "Enable graphics API validation layers");
    args.flag("-dx12",       graphics,  "Force DirectX 12 on Windows", GraphicBackend::DirectX12);

    args.parameter("-g",  gpath,        "Set the path to the Gothic game data");
    args.parameter("-w",  wrldDef,      "Set the startup world (default newworld.zen)");
    args.parameter("-rt", isRQuery,     "Enable or disable ray queries");
    args.parameter("-ms", isMeshSh,     "Enable or disable meshlets");
    args.parameter("-bl", isBindlessSh, "Enable or disable bindless rendering (debug only)");
    args.parameter("-aa", aaPresetId,   "Set anti-aliasing (0 off, 1 medium, 2 ultra)");
    args.parameter("-gi", isGi,         "Set global illumination (0 off, 1 probes, 2 IrrC, 3 microrendering)");

    args.parameter("-benchmark", isBenchmark, "Run the benchmark with optional ci mode");
    args.save     ("-save", saveDef, "Load a numbered save slot or q for the quicksave at startup");
    args.shadow   ("-vsm",  ShadowMethod::VirtualShadowMap, shadowEnable, shadowDisable, "Toggle virtual shadow maps");
    args.shadow   ("-rtsm", ShadowMethod::SoftwareRayTracing, shadowEnable, shadowDisable, "Toggle ray-traced shadows");
    args.prefix   ("-game:", mod, "Set the mod manifest file for GothicStarter compatibility");

    args.world  ("-3d",       wrldDef,      "Same as -w, for original game compatibility");
    args.player ("-player",   plDef,        "Set the script instance of the player (default PC_HERO)");
    args.time   ("-time",     startTimeDef, "Set the start time of a new game (default 8:00)");
    args.vanilla("-zWindow",  isWindow,     "Same as -window, for original game compatibility");
    args.vanilla("-zNoMusic", noMusic,      "Disable music");
    args.vanilla("-zNoSound", noSound,      "Disable sound effects and speech");
    }

  if(gpath.empty()) {
    InstallDetect inst;
    gpath = inst.detectG2();
#if defined(__APPLE__)
    if(!gpath.empty() && gpath==inst.applicationSupportDirectory()) {
      std::filesystem::current_path(gpath);
      }
#endif
    }

  for(auto& i:gpath)
    if(i=='\\')
      i='/';

  if(gpath.size()>0 && gpath.back()!='/')
    gpath.push_back('/');

  gscript   = nestedPath({u"_work",u"Data",u"Scripts", u"_compiled"}, Dir::FT_Dir);
  gcutscene = nestedPath({u"_work",u"Data",u"Scripts", u"content",u"CUTSCENE"}, Dir::FT_Dir);

  gmod = TextCodec::toUtf16(mod);
  if(!gmod.empty())
    gmod = nestedPath({u"system", gmod.c_str()}, Dir::FT_File);

  if(!validateGothicPath()) {
    if(gpath.empty()) {
      Log::e("Gothic path is not provided. Please use command line argument -g <path>");
      } else {
      Log::e("Invalid gothic path: \"",TextCodec::toUtf8(gpath),"\"");
      }
    throw GothicNotFoundException("gothic not found!"); // TODO: user-friendly message-box
    }
  }

const CommandLine& CommandLine::inst() {
  assert(instance!=nullptr);
  return *instance;
  }

CommandLine::GraphicBackend CommandLine::graphicsApi() const {
  return graphics;
  }

std::u16string_view CommandLine::rootPath() const {
  return gpath;
  }

std::u16string CommandLine::scriptPath() const {
  return gscript;
  }

std::u16string CommandLine::scriptPath(ScriptLang lang) const {
  const char16_t* scripts = toString(lang);
  return nestedPath({u"_work",u"Data",scripts,u"_compiled"},Dir::FT_Dir);
  }

std::u16string CommandLine::cutscenePath() const {
  return gcutscene;
  }

std::u16string CommandLine::cutscenePath(ScriptLang lang) const {
  const char16_t* scripts = toString(lang);
  return nestedPath({u"_work",u"Data",scripts},Dir::FT_Dir);
  }

std::u16string CommandLine::nestedPath(const std::initializer_list<const char16_t*>& name, Tempest::Dir::FileType type) const {
  return FileUtil::nestedPath(gpath, name, type);
  }

bool CommandLine::validateGothicPath() const {
  if(gpath.empty())
    return false;
  if(!FileUtil::exists(gscript))
    return false;
  if(!FileUtil::exists(nestedPath({u"Data"},Dir::FT_Dir)))
    return false;
  if(!FileUtil::exists(nestedPath({u"_work",u"Data"},Dir::FT_Dir)))
    return false;
  return true;
  }
