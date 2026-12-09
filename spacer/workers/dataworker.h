#pragma once

#include <thread>
#include <mutex>
#include <condition_variable>

#include <Tempest/StorageBuffer>

#include "graphics/meshobjects.h"
#include "graphics/sceneglobals.h"
#include "graphics/visualobjects.h"

class ProjectItem;

class DataWorker {
  public:
    DataWorker();
    ~DataWorker();

    static DataWorker& inst();
    static void        load(const ProjectItem& it);
    static void        unloadAll();
    static bool        needUpdate();

  private:
    void exec();
    void pushItem(const ProjectItem& it);
    bool popItem(ProjectItem& out);
    void commit(ProjectItem& out, std::function<void ()> func);
    void implUnloadAll();

    auto createPreview(const ProtoMesh& proto) -> std::shared_ptr<Tempest::Texture2d>;
    auto createPreview(const Tempest::Vec3& rot, const ProtoMesh& proto) -> std::shared_ptr<Tempest::Texture2d>;

    std::thread              th;

    std::mutex               sync;
    std::condition_variable  workWait;
    std::vector<ProjectItem> items;
    std::atomic_int          updateHint = {};
    bool                     isExit = false;

    struct {
      SceneGlobals           scene;
      VisualObjects          visual   = {scene, std::pair<Tempest::Vec3,Tempest::Vec3>()};
      MeshObjects            itmGroup = {visual};
      Tempest::StorageBuffer bones;
      Tempest::ZBuffer       depth;
      } render;
  };
