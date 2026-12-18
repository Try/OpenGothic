#include "rtscene.h"

#include "graphics/mesh/submesh/animmesh.h"
#include "graphics/mesh/submesh/staticmesh.h"

using namespace Tempest;

bool RtScene::isSupported(Material::AlphaFunc alpha, Category cat) const {
  if(inGamePt)
    return true;

  if(cat!=RtScene::Landscape && cat!=RtScene::Static)
    return false; // not supported
  if(alpha!=Material::Solid && alpha!=Material::AlphaTest && alpha!=Material::Water)
    return false; // not supported
  return true;
  }

RtScene::RtScene() {
  }

void RtScene::notifyTlas(const Material& mat, Category cat) const {
  if(!isSupported(mat.alpha, cat))
    return;
  needToUpdate.store(true, std::memory_order_relaxed);
  }

bool RtScene::isUpdateRequired() const {
  return needToUpdate.load(std::memory_order_relaxed);
  }

void RtScene::addInstance(const Matrix4x4& pos, const AccelerationStructure& blas,
                          const Material& mat, const StaticMesh& mesh, size_t firstIndex, size_t iboLength,
                          Category cat, uint16_t bucketId) {
  if(!isSupported(mat.alpha, cat))
    return;

  RtObjectDesc desc   = {};
  desc.bucketId       = bucketId;
  desc.vboId          = bucketId;
  desc.firstPrimitive = uint32_t(firstIndex / 3) & 0x00FFFFFF;
  if(mat.alpha==Material::Solid)
    desc.bits |= 0x1;
  if(mat.alpha==Material::Water)
    desc.bits |= 0x2;

  RtInstance ix;
  ix.mat  = pos;
  ix.id   = uint32_t(build.rtDesc.size());
  ix.blas = &blas;
  if(mat.alpha==Material::Water)
    ix.flags = RtInstanceFlags::Opaque;
  else if(mat.alpha!=Material::Solid)
    ix.flags = RtInstanceFlags::NonOpaque;
  else
    ix.flags = RtInstanceFlags::Opaque;
  ix.flags = ix.flags | RtInstanceFlags::CullFlip;

  if(mat.alpha==Material::Solid)
    ix.mask = CullMask::CM_Opaque;
  else if(mat.alpha==Material::AlphaTest)
    ix.mask = CullMask::CM_Transparent;
  else if(mat.alpha==Material::Water)
    ix.mask = CullMask::CM_Water;
  else
    ix.mask = CullMask::CM_Unknown;

  if(mat.alpha==Material::Solid && cat==Landscape) {
    build.staticOpaque.geom  .push_back({mesh.vbo, mesh.ibo, firstIndex, iboLength});
    build.staticOpaque.rtDesc.push_back(desc);
    return;
    }
  if(mat.alpha==Material::AlphaTest && cat==Landscape) {
    build.staticAt.geom  .push_back({mesh.vbo, mesh.ibo, firstIndex, iboLength});
    build.staticAt.rtDesc.push_back(desc);
    return;
    }

  build.inst.push_back(ix);
  build.rtDesc.push_back(desc);
  }

void RtScene::addSkin(const RtGeometry& geometry, Material::AlphaFunc alpha, uint32_t bucketId, uint32_t vboId) {
  RtObjectDesc desc   = {};
  desc.bucketId       = bucketId;
  desc.vboId          = vboId;
  desc.firstPrimitive = uint32_t(geometry.iboOffset / 3) & 0x00FFFFFF;
  desc.bits           = alpha == Material::Solid ? 0x1 : 0;

  auto& batch = alpha == Material::Solid ? build.skinOpaque : build.skinAt;
  batch.geom.push_back(geometry);
  batch.rtDesc.push_back(desc);
  }

void RtScene::addInstance(const BuildBlas& ctx, Tempest::AccelerationStructure& blas, RtInstanceFlags flags, uint8_t mask) {
  Resources::recycle(std::move(blas));
  if(ctx.geom.empty())
    return;

  auto& device = Resources::device();
  blas         = device.blas(ctx.geom);

  Tempest::RtInstance ix;
  ix.mat   = Matrix4x4::mkIdentity();
  ix.id    = uint32_t(build.rtDesc.size());
  ix.mask  = mask;
  ix.flags = ix.flags | flags;
  ix.flags = ix.flags | RtInstanceFlags::CullFlip;
  ix.blas  = &blas;
  build.inst.push_back(ix);

  build.rtDesc.insert(build.rtDesc.end(), ctx.rtDesc.begin(), ctx.rtDesc.end());
  }

void RtScene::setInGamePt(bool isInGamePt) {
  if(isInGamePt == inGamePt)
    return;
  inGamePt     = isInGamePt;
  needToUpdate = true;
  }

void RtScene::buildTlas() {
  needToUpdate = false;

  addInstance(build.staticOpaque, blasStaticOpaque, Tempest::RtInstanceFlags::Opaque);
  addInstance(build.staticAt, blasStaticAt, Tempest::RtInstanceFlags::NonOpaque);
  addInstance(build.skinOpaque, blasSkinOpaque, RtInstanceFlags::Opaque, CM_Opaque);
  addInstance(build.skinAt, blasSkinAt, RtInstanceFlags::NonOpaque, CM_Transparent);

  Resources::recycle(std::move(rtDesc));
  Resources::recycle(std::move(tlas));

  if(!build.inst.empty()) {
    auto& device = Resources::device();
    rtDesc       = device.ssbo(build.rtDesc);
    tlas         = device.tlas(build.inst);
    }

  build = Build();
  }

void RtScene::updateDescriptors(const std::vector<DrawBuckets::Bucket>& buckets,
                                const std::vector<const StorageBuffer*>& skinVbos, bool skinDescriptorsDirty) {
  if(bucketCount == buckets.size() && !skinDescriptorsDirty)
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
  vbo = device.descriptors(vertices);
  }
