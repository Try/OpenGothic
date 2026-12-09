#include "assets.h"

#include <Tempest/Application>
#include <Tempest/Device>
#include <Tempest/MemReader>

#include "assetfile.h"
#include "shader.h"

using namespace Tempest;

static Assets* instance = nullptr;

static RenderPipeline createGizmoPipeline(Device& device) {
  auto vert = GothicShader::get("gizmo.vert.sprv");
  auto frag = GothicShader::get("gizmo.frag.sprv");
  auto vs   = device.shader(vert.data, vert.len);
  auto fs   = device.shader(frag.data, frag.len);
  RenderState state;
  state.setBlendSource(RenderState::BlendMode::SrcAlpha);
  state.setBlendDest  (RenderState::BlendMode::OneMinusSrcAlpha);
  return device.pipeline(Triangles, state, vs, fs);
  }

static RenderPipeline createGizmoGuide(Device& device) {
  auto vert = GothicShader::get("gizmo_guide.vert.sprv");
  auto frag = GothicShader::get("gizmo_guide.frag.sprv");
  auto vs   = device.shader(vert.data, vert.len);
  auto fs   = device.shader(frag.data, frag.len);
  return device.pipeline(Lines, RenderState(), vs, fs);
  }

static RenderPipeline createLightImposter(Device& device) {
  RenderState state;
  state.setZTestMode    (RenderState::ZTestMode::Less);
  state.setZWriteEnabled(true);
  state.setBlendSource  (RenderState::BlendMode::SrcAlpha);
  state.setBlendDest    (RenderState::BlendMode::OneMinusSrcAlpha);
  state.setCullFaceMode (RenderState::CullMode::Front);

  auto vert = GothicShader::get("light_imposter.vert.sprv");
  auto frag = GothicShader::get("light_imposter.frag.sprv");
  auto vs   = device.shader(vert.data, vert.len);
  auto fs   = device.shader(frag.data, frag.len);
  return device.pipeline(Triangles, state, vs, fs);
  }

Assets::Assets(Device& device, TextureAtlas& atlas)
  : gizmoPipeline(createGizmoPipeline(device)), gizmoGuide(createGizmoGuide(device)),
    lightImposter(createLightImposter(device)) {
  instance = this;

  fntSmall = Application::font();
  fntApp   = Application::font();

  ic.close      = Icon(AssetFile::pixmap("close.png"), atlas);
  ic.close_save = Icon(AssetFile::pixmap("close_save.png"), atlas);
  ic.more       = Icon(AssetFile::pixmap("more.png"), atlas);

  ic.add        = Icon(AssetFile::pixmap("add.png"), atlas);
  ic.target     = Icon(AssetFile::pixmap("target.png"), atlas);
  ic.locationSearching = Icon(AssetFile::pixmap("location_searching.png"), atlas);
  ic.search     = Icon(AssetFile::pixmap("search.png"), atlas);
  ic.filterList = Icon(AssetFile::pixmap("filter_list.png"), atlas);
  ic.settingsPhotoCamera = Icon(AssetFile::pixmap("settings_photo_camera.png"), atlas);

  ic.down       = Icon(AssetFile::pixmap("down.png"), atlas);
  ic.up         = Icon(AssetFile::pixmap("up.png"), atlas);

  ic.tri_close      = Icon(AssetFile::pixmap("tri_close.png"), atlas);
  ic.tri_open       = Icon(AssetFile::pixmap("tri_open.png"), atlas);
  ic.tri_open_small = Icon(AssetFile::pixmap("tri_open_small.png"), atlas);

  ic.check_off      = Icon(AssetFile::pixmap("check_off.png"), atlas);
  ic.check_on       = Icon(AssetFile::pixmap("check_on.png"), atlas);

  ic.file_project   = Icon(AssetFile::pixmap("file_project.png"), atlas);
  ic.file_large     = Icon(AssetFile::pixmap("file_large.png"), atlas);
  ic.file_script    = Icon(AssetFile::pixmap("file_script.png"), atlas);
  ic.folder_large   = Icon(AssetFile::pixmap("folder_large.png"), atlas);

  ic.circle         = Icon(AssetFile::pixmap("circle.png"), atlas);

  im.pointLight = device.texture(AssetFile::pixmap("point_light.png"));
  }

Assets::~Assets() {
  instance = nullptr;
  }

const Assets& Assets::inst() {
  return *instance;
  }
