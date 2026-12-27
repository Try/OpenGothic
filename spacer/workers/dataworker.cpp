#include "dataworker.h"

#include <Tempest/Log>
#include <Tempest/Fence>

#include "graphics/inventoryrenderer.h"
#include "graphics/mesh/pose.h"
#include "objects/worldedit.h"
#include "project/projectitem.h"
#include "graphics/shaders.h"
#include "utils/fileext.h"
#include "utils/workers.h"
#include "resources.h"
#include "gothic.h"

using namespace Tempest;

static DataWorker* instance = nullptr;

DataWorker::DataWorker() {
  instance = this;

  Tempest::Matrix4x4 p, mv, shMv[Resources::ShadowLayers];
  p.identity();
  mv.identity();
  mv.scale(0.8f,1.f,1.f);
  render.scene.setViewProject(mv,p,0,1,shMv);

  implUnloadAll();
  }

DataWorker::~DataWorker() {
  {
    std::lock_guard<std::mutex> lock(sync);
    isExit = true;
  }
  workWait.notify_all();
  th.join();
  instance = nullptr;
  }

DataWorker& DataWorker::inst() {
  return *instance;
  }

void DataWorker::load(const ProjectItem& it) {
  instance->pushItem(it);
  }

void DataWorker::unloadAll() {
  instance->implUnloadAll();
  }

bool DataWorker::needUpdate() {
  return instance->updateHint.exchange(0)!=0;
  }

void DataWorker::implUnloadAll() {
  {
    std::lock_guard<std::mutex> lock(sync);
    isExit = true;
  }
  workWait.notify_all();
  if(th.joinable())
    th.join();

  std::lock_guard<std::mutex> lock(instance->sync);
  isExit = false;
  items.clear();
  th = std::thread([this](){
    Workers::setThreadName("Data thread");
    exec();
    });
  }

void DataWorker::exec() {
  while(true) {
    ProjectItem it;
    if(!popItem(it))
      return;

    const auto type = it.type();
    //TODO: loader by full name?! Doesn't seem to apply to how gothic game is structured...
    if(type==ProjectItem::T_StaticMesh || type==ProjectItem::T_AnimMesh) {
      auto name = std::string(it.name());
      FileExt::exchangeExt(name, "MRM", "3DS");
      if(FileExt::hasExt(name,"ASC")) {
        auto mdl = name;
        FileExt::exchangeExt(mdl, "ASC", "MDL");
        if(Resources::vdfsIndex().find(mdl) != nullptr)
          name = std::move(mdl);
        }
      if(auto proto = Resources::loadMesh(name)) {
        auto ret = createPreview(*proto);
        commit(it, [&](){
          it.setPreview(ret);
          it.setPayload(proto);
          });
        } else {
        Log::d(it.name()," - unable to load mesh");
        it.setError();
        }
      }
    else if(type==ProjectItem::T_ScriptItem) {
      bool valid = (it.data!=nullptr && it.data->item!=nullptr);
      auto name  = valid ? it.data->item->visual.c_str() : "";
      if(auto proto = Resources::loadMesh(name)) {
        auto ret = createPreview(InventoryRenderer::itemRotation(*it.data->item), *proto);
        commit(it, [&](){
          it.setPreview(ret);
          });
        }
      }
    else if(type==ProjectItem::T_Texture) {
      auto name = std::string(it.name());
      if(FileExt::hasExt(name,"TEX") && name.ends_with("-C.TEX")) {
        name.resize(name.size() - 6);
        name += ".TGA";
        }
      if(auto proto = Resources::loadTexture(name)) {
        commit(it, [&]() {
          auto ptr = std::shared_ptr<const Texture2d>(proto, [](const Texture2d*){});
          it.setPreview(ptr);
          it.setPayload(proto);
          });
        } else {
        Log::d(it.name()," - unable to load texture");
        it.setError();
        }
      }
    else if(type==ProjectItem::T_World) {
      try {
        auto ptr = std::make_shared<WorldEdit>(it.name());
        commit(it, [&]() {
          it.setPayload(ptr);
          });
        }
      catch(...){
        Log::d(it.name()," - unable to load world");
        it.setError();
        }
      }
    else if(type==ProjectItem::T_Script) {
      try {
        RFile fin(it.path());
        std::string text(fin.size(), '\0');
        fin.read(text.data(), text.size());

        commit(it, [&]() {
          it.setPayload(std::make_shared<std::string>(std::move(text)));
          });
        }
      catch(...){
        Log::d(it.name()," - unable to load script");
        it.setError();
        }
      }
    }
  }

void DataWorker::pushItem(const ProjectItem& it) {
  {
    std::lock_guard<std::mutex> lock(sync);
    if (isExit)
        return;
    if(it.isPending())
      return;
    for(auto& i:items)
      if(i.data==it.data)
        return;
    items.push_back(std::move(it));
    items.back().setPending();
  }
  workWait.notify_all();
  }

bool DataWorker::popItem(ProjectItem& out) {
  std::unique_lock<std::mutex> lock(sync);
  workWait.wait(lock, [this] { return isExit || !items.empty(); });
  if(isExit)
    return false;

  out = std::move(items.back());
  items.pop_back();
  return true;
  }

void DataWorker::commit(ProjectItem& out, std::function<void()> func) {
  std::unique_lock<std::mutex> lock(sync);
  items.erase(std::remove_if(items.begin(), items.end(), [&](const ProjectItem& it) { return it.data == out.data; }), items.end());
  func();
  updateHint.fetch_add(1);
  }

auto DataWorker::createPreview(const ProtoMesh& proto) -> std::shared_ptr<Texture2d> {
  static const float invX = 180;
  static const float invY = 0;
  static const float invZ = 45;
  return createPreview(Vec3(invX, invY, invZ), proto);
  }

auto DataWorker::createPreview(const Vec3& rot, const ProtoMesh& proto) -> std::shared_ptr<Texture2d> {
  auto       mesh     = MeshObjects::Mesh(render.itmGroup, proto, 0, 0, 0, false);
  const auto identity = Matrix4x4::mkIdentity();
  const bool skinned  = proto.skeleton != nullptr && !proto.skined.empty();
  Pose       pose;
  if(proto.skeleton!=nullptr) {
    pose.setFlags(Pose::NoTranslation);
    pose.setSkeleton(proto.skeleton.get());
    mesh.setSkeleton(proto.skeleton.get());
    mesh.setPose(identity, pose);
    } else {
    mesh.setObjMatrix(identity);
    }

  auto   bbox = proto.bbox();
  Bounds fallback;
  if(skinned && (bbox[1]-bbox[0]).length()==0) {
    fallback = mesh.bounds();
    bbox     = fallback.bbox;
    }

  Tempest::Matrix4x4 viewMat;
  // inventory-like view
  {
  float    sz  = (bbox[1]-bbox[0]).length();
  auto     mv  = (bbox[1]+bbox[0])*0.5f;
  //mv = Vec3(mv.x,mv.y,mv.z);
  sz = 2.f/sz;
  if(sz>0.1f)
    sz=0.1f;

  Tempest::Matrix4x4 mat;
  mat.identity();
  mat.rotateOX(rot.x);
  mat.rotateOZ(rot.z);
  mat.rotateOY(rot.y);
  for(int i=0; i<3; ++i){
    auto trX = mat.at(i,0);
    auto trY = mat.at(i,2);
    mat.set(i,0,trY);
    mat.set(i,2,trX);
    }
  mat.scale(sz);
  mat.translate(-mv);

  viewMat = mat;
  }

  auto&         shaders = Shaders::inst();
  auto&         device  = Resources::device();
  auto          cmd     = device.commandBuffer();
  auto          img     = device.attachment(TextureFormat::RGBA8, 128, 128, false);
  if(render.depth.isEmpty())
    render.depth = device.zbuffer(TextureFormat::Depth16, img.w(), img.h());

  if(skinned) {
    const size_t boneBytes = Resources::MAX_NUM_SKELETAL_NODES * sizeof(Matrix4x4);
    if(render.bones.isEmpty())
      render.bones = Resources::ssbo(nullptr, boneBytes);
    render.bones.update(pose.transform(), 0, boneBytes);
    }

  {
    auto enc = cmd.startEncoding(device);
    enc.setFramebuffer({{img, Vec4(0), Tempest::Preserve}}, {render.depth, 1.f, Tempest::Discard});

    Tempest::Matrix4x4 mv = Tempest::Matrix4x4::mkIdentity();
    mv.translate(0, 0, 0.5f);
    mv.scale(0.8f, 1.f, 0.25f);
    mv.mul(viewMat);

    for(size_t i=0; i<mesh.nodesCount(); ++i) {
      auto  n = mesh.node(i);
      auto& m = n.material();

      if(auto s = n.mesh()) {
        auto sl = n.meshSlice();
        auto p  = mv;
        p.mul(n.position());

        enc.setBinding(0, *m.tex);
        enc.setPushData(p);
        enc.setPipeline(shaders.inventory);
        enc.draw(s->vbo, s->ibo, sl.first, sl.second);
        }
      }

    if(skinned) {
      enc.setPipeline(shaders.inventorySkinned);
      enc.setBinding(1, render.bones);
      enc.setPushData(mv);
      for(auto& skin : proto.skined) {
        for(auto& sub : skin.sub) {
          if(sub.material.tex == nullptr)
            continue;
          enc.setBinding(0, *sub.material.tex);
          enc.draw(skin.vbo, skin.ibo, sub.iboOffset, sub.iboSize);
          }
        }
      }
  }
  device.submit(cmd).wait();
  return std::make_shared<Texture2d>(std::move(textureCast<Texture2d&>(img)));
  }
