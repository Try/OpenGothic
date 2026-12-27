#pragma once

#include <Tempest/Color>
#include <Tempest/Font>
#include <Tempest/Icon>
#include <Tempest/RenderPipeline>

class Assets {
  public:
    Assets(Tempest::Device& device, Tempest::TextureAtlas& atlas);
    ~Assets();

    static const Assets& inst();

    struct {
      Tempest::Color panel      = {0.150f, 0.150f, 0.150f, 1.f};
      Tempest::Color workspace  = {0.260f, 0.260f, 0.260f, 1.f};
      Tempest::Color workspaceD = {0.100f, 0.100f, 0.100f, 1.f};
      Tempest::Color menu       = {0.250f, 0.250f, 0.250f, 1.f};
      Tempest::Color highlight  = {0.f,    0.45f,  0.900f, 1.f};
      } colors;

    struct {
      Tempest::Icon close;
      Tempest::Icon close_save;
      Tempest::Icon more;
      Tempest::Icon add;
      Tempest::Icon target;
      Tempest::Icon locationSearching;
      Tempest::Icon search;
      Tempest::Icon filterList;
      Tempest::Icon settingsPhotoCamera;
      Tempest::Icon down, up;
      Tempest::Icon tri_close, tri_open, tri_open_small;
      Tempest::Icon check_off, check_on;

      Tempest::Icon file_project;
      Tempest::Icon file_large;
      Tempest::Icon file_script;
      Tempest::Icon folder_large;

      Tempest::Icon circle;
      } ic;

    struct {
      Tempest::Texture2d pointLight;
      } im;

    Tempest::Font fntSmall, fntApp;
    const Tempest::RenderPipeline gizmoPipeline;
    const Tempest::RenderPipeline gizmoGuide;
    const Tempest::RenderPipeline lightImposter;
  };
