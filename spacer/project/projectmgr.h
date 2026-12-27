#pragma once

#include <Tempest/Signal>
#include <cstddef>
#include <filesystem>
#include <zenkit/DaedalusScript.hh>

#include "project/projectitem.h"

namespace zenkit
{
  class VfsNode;
};

class Gothic;
class GameModDescriptor;

class ProjectMgr {
  public:
    ProjectMgr();
    ~ProjectMgr();

    static ProjectMgr& inst();

    bool         hasVisibleProject() const;
    void         unloadAll();
    bool         addProject(const std::filesystem::path& proj);

    size_t       vdfCount() const;
    ProjectItem  vdf(size_t id);
    ProjectItem  root();
    ProjectItem  cItemRoot();
    ProjectItem  soundRoot();
    ProjectItem  lightsRoot();
    ProjectItem  scriptRoot();
    auto         scriptFunctions() const -> const std::vector<std::string>&;

    ProjectItem  find(std::string_view name);
    ProjectItem  findCItem(std::string_view name);

  private:
    std::shared_ptr<ProjectItem::Data> mkIndex(const zenkit::VfsNode& node, size_t depth, const std::string& prefix);
    std::shared_ptr<ProjectItem::Data> mkIndexItems(zenkit::DaedalusScript& script);
    static std::shared_ptr<ProjectItem::Data> mkIndexSounds(const ProjectItem::Data& root);
    std::shared_ptr<ProjectItem::Data> mkIndexLightPresets(ProjectItem asset);
    std::shared_ptr<ProjectItem::Data> mkIndexScripts(const GameModDescriptor& d, std::string_view root);
    void addScriptSources(std::shared_ptr<ProjectItem::Data> out, std::string_view root, std::string_view path);

    static void mkIndexSounds(const ProjectItem::Data& node, ProjectItem::Data& index);

    ProjectItem  find(const ProjectItem& itm, std::string_view name);
    ProjectItem  findCItem(const ProjectItem& itm, std::string_view name);

    zenkit::DaedalusScript loadScript(std::string_view name);

    std::vector<std::string>           functions;
    std::shared_ptr<Gothic>            gothic;
    std::shared_ptr<ProjectItem::Data> rootItem;
    std::shared_ptr<ProjectItem::Data> itemRoot;
    std::shared_ptr<ProjectItem::Data> soundItemRoot;
    std::shared_ptr<ProjectItem::Data> lightPresetsRoot;
    std::shared_ptr<ProjectItem::Data> srcDatRoot;
  };
