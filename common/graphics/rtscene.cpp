#include "rtscene.h"

#include <cassert>

#include "mesh/submesh/animmesh.h"
#include "mesh/submesh/staticmesh.h"
#include "visualobject.h"

using namespace Tempest;

void RtScene::invalidateLandscape() const {
  landscapeDirty.store(true, std::memory_order_relaxed);
  }

void RtScene::invalidateStatic() const {
  staticDirty.store(true, std::memory_order_relaxed);
  }

void RtScene::update(const Input& input, bool gamePt) {
  const bool rebuildLandscape = landscapeDirty.exchange(false, std::memory_order_relaxed);
  const bool staticChanged    = staticDirty.exchange(false, std::memory_order_relaxed);
  const bool rebuildStatic    = rebuildLandscape || staticChanged || inGamePt != gamePt;
  inGamePt = gamePt;

  if(!rebuildStatic && !inGamePt)
    return;

  if(rebuildLandscape)
    updateLandscape(input);
  if(rebuildStatic)
    updateStatic(input);
  updateDynamic(input);
  updateDescriptors(input);
  buildTlas();
  }

static bool isBatchedLandscape(const VisualObject& obj, Material::AlphaFunc alpha) {
  return obj.type == DrawCommands::Landscape && (alpha == Material::Solid || alpha == Material::AlphaTest);
  }

void RtScene::updateLandscape(const Input& input) {
  truncate({});
  for(const auto& obj : input.objects) {
    if(obj.isEmpty() || obj.type != DrawCommands::Landscape)
      continue;

    const auto  id     = obj.bucketId.toInt();
    const auto& bucket = input.buckets[id];
    const auto  alpha  = bucket.mat.alpha;
    if(!isBatchedLandscape(obj, alpha))
      continue;

    const auto& mesh = *bucket.staticMesh;
    const auto  geom = RtGeometry(mesh.vbo, mesh.ibo, obj.iboOff, obj.iboLen);
    selectBatch(landscape, alpha).addGeometry(geom, makeDesc(id, id, obj.iboOff, alpha));
    }
  buildBlasGroup(landscape, 0xFF, 0xFF);
  landscapeEnd = counts();
  }

void RtScene::updateStatic(const Input& input) {
  truncate(landscapeEnd);
  for(const auto& obj : input.objects) {
    if(obj.isEmpty() || (obj.type != DrawCommands::Static && obj.type != DrawCommands::Landscape))
      continue;

    const auto& bucket = input.buckets[obj.bucketId.toInt()];
    const auto  alpha  = bucket.mat.alpha;
    if(isBatchedLandscape(obj, alpha))
      continue;
    if(!inGamePt && alpha != Material::Solid && alpha != Material::AlphaTest && alpha != Material::Water)
      continue;
    addMesh(obj, bucket);
    }
  staticEnd = counts();
  }

void RtScene::updateDynamic(const Input& input) {
  truncate(staticEnd);
  if(inGamePt) {
    for(auto id : input.movables) {
      const auto& obj = input.objects[id];
      addMesh(obj, input.buckets[obj.bucketId.toInt()]);
      }
    
    for (auto id : input.farMorphs) {
      const auto& obj = input.objects[id];
      addMesh(obj, input.buckets[obj.bucketId.toInt()]);
    }
    for(const auto& part : input.skins) {
      const auto alpha = input.buckets[part.bucketId].mat.alpha;
      const auto desc  = makeDesc(part.bucketId, part.vboId, part.geometry.iboOffset, alpha, part.prevVboId);
      if(alpha == Material::Solid || alpha == Material::AlphaTest)
        selectBatch(skins, alpha).addGeometry(part.geometry, desc);
      else if(alpha == Material::Water)
        morphWater.addGeometry(part.geometry, desc);
      else
        morphOther.addGeometry(part.geometry, desc);
      }
    }

  buildBlasGroup(skins, CM_Opaque, CM_Transparent);
  buildBlas(morphWater, RtInstanceFlags::Opaque, CM_Water);
  buildBlas(morphOther, RtInstanceFlags::NonOpaque, CM_Unknown);
  }

auto RtScene::makeDesc(uint32_t bucketId, uint32_t vboId, size_t firstIndex, Material::AlphaFunc alpha,
                       uint32_t prevVboId) -> RtObjectDesc {
  RtObjectDesc desc   = {};
  desc.bucketId       = bucketId;
  desc.vboId          = vboId;
  desc.prevVboId      = prevVboId;
  desc.firstPrimitive = uint32_t(firstIndex / 3) & 0x00FFFFFF;
  if(alpha == Material::Solid)
    desc.bits |= 0x1;
  if(alpha == Material::Water)
    desc.bits |= 0x2;
  return desc;
  }

void RtScene::addMesh(const VisualObject& obj, const DrawBuckets::Bucket& bucket) {
  obj.rtInstanceId = uint32_t( - 1);
  const auto* blas = bucket.staticMesh->blas(obj.iboOff, obj.iboLen);
  if(blas == nullptr)
    return;

  const auto id    = obj.bucketId.toInt();
  const auto alpha = bucket.mat.alpha;
  const auto desc  = makeDesc(id, id, obj.iboOff, alpha);
  
  const bool opaque = alpha == Material::Solid || alpha == Material::Water;
  RtInstance ix;
  ix.mat   = obj.pos;
  ix.blas  = blas;
  ix.flags = (opaque ? RtInstanceFlags::Opaque : RtInstanceFlags::NonOpaque) | RtInstanceFlags::CullFlip;
  switch(alpha) {
    case Material::Solid:     ix.mask = CM_Opaque;      break;
    case Material::AlphaTest: ix.mask = CM_Transparent; break;
    case Material::Water:     ix.mask = CM_Water;       break;
    default:                  ix.mask = CM_Unknown;     break;
    }
  obj.rtInstanceId = addInstance(ix, {&desc, 1});
  }

uint32_t RtScene::addInstance(const RtInstance& instance, std::span<const RtObjectDesc> desc) {
  assert(!desc.empty());
  auto& ix = instances.emplace_back(instance);
  ix.id    = uint32_t(descriptors.size());
  descriptors.insert(descriptors.end(), desc.begin(), desc.end());
  return uint32_t(instances.size() - 1);
  }

auto RtScene::counts() const -> Counts {
  return {instances.size(), descriptors.size()};
  }

void RtScene::truncate(Counts end) {
  assert(end.instances <= instances.size() && end.descriptors <= descriptors.size());
  instances.resize(end.instances);
  descriptors.resize(end.descriptors);
  }

void RtScene::setInstancePosition(uint32_t instanceId, const Matrix4x4& pos) {
  // note: wind animations are updated before the Rt, so instanceId=-1 always on the 1st frame
  if(instanceId < instances.size())
    instances[instanceId].mat = pos;
  }

auto RtScene::selectBatch(BlasGroup& group, Material::AlphaFunc alpha) -> BlasBatch& {
  assert(alpha == Material::Solid || alpha == Material::AlphaTest);
  return alpha == Material::Solid ? group.opaque : group.alphaTest;
  }

void RtScene::BlasBatch::addGeometry(const RtGeometry& geometry, const RtObjectDesc& desc) {
  geom.push_back(geometry);
  rtDesc.push_back(desc);
  }

void RtScene::buildBlasGroup(BlasGroup& group, uint8_t opaqueMask, uint8_t atMask) {
  buildBlas(group.opaque, RtInstanceFlags::Opaque, opaqueMask);
  buildBlas(group.alphaTest, RtInstanceFlags::NonOpaque, atMask);
  }

void RtScene::buildBlas(BlasBatch& batch, RtInstanceFlags flags, uint8_t mask) {
  assert(batch.geom.size() == batch.rtDesc.size());
  Resources::recycle(std::move(batch.blas));
  if(batch.geom.empty())
    return;

  batch.blas = Resources::device().blas(batch.geom);
  if(!batch.blas.isEmpty()) {
    RtInstance ix;
    ix.blas  = &batch.blas;
    ix.flags = flags | RtInstanceFlags::CullFlip;
    ix.mask  = mask;
    addInstance(ix, batch.rtDesc);
    }

  batch.geom.clear();
  batch.rtDesc.clear();
  }

void RtScene::buildTlas() {
  Resources::recycle(std::move(rtDesc));
  Resources::recycle(std::move(tlas));
  if(instances.empty())
    return;

  auto& device = Resources::device();
  rtDesc       = device.ssbo(descriptors);
  tlas         = device.tlas(instances);
  }

void RtScene::updateDescriptors(const Input& input) {
  const auto buckets  = input.buckets;
  const auto skinVbos = input.skinVbos;
  if(bucketCount == buckets.size() && !input.skinDescriptorsDirty)
    return;

  auto& device = Resources::device();
  if(bucketCount != buckets.size()) {
    std::vector<const Texture2d*>     textures;
    std::vector<const StorageBuffer*> indices;
    textures.reserve(buckets.size());
    indices.reserve(buckets.size());
    for(const auto& b : buckets) {
      textures.push_back(b.mat.tex);
      indices.push_back(b.staticMesh != nullptr ? &b.staticMesh->ibo : &b.animMesh->ibo);
      }
    Resources::recycle(std::move(tex));
    Resources::recycle(std::move(ibo));
    tex         = device.descriptors(textures);
    ibo         = device.descriptors(indices);
    bucketCount = buckets.size();
    }

  std::vector<const StorageBuffer*> vertices;
  vertices.reserve(bucketCount + skinVbos.size());
  for(const auto& b : buckets)
    vertices.push_back(b.staticMesh != nullptr ? &b.staticMesh->vbo : nullptr);
  vertices.insert(vertices.end(), skinVbos.begin(), skinVbos.end());
  Resources::recycle(std::move(vbo));

  constexpr size_t step = 1024;
  const size_t     capacity = (vertices.size() + step - 1) / step * step;
  vertices.resize(capacity, nullptr);//to avoid stutters
  vbo = device.descriptors(vertices);
  }

