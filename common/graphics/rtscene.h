#pragma once

#include <Tempest/AccelerationStructure>
#include <Tempest/DescriptorArray>
#include <Tempest/StorageBuffer>
#include <Tempest/Texture2d>
#include <atomic>
#include <vector>

#include "graphics/drawbuckets.h"
#include "graphics/material.h"

class StaticMesh;

class RtScene {
  public:
    RtScene();

    enum Category : uint8_t {
      None,
      Landscape,
      Static,
      Movable,
      };

    enum CullMask : uint32_t {
      CM_Opaque      = 0x1,
      CM_Transparent = 0x2,
      CM_Water       = 0x4,
      CM_Unknown     = 0x80,
      };

    struct RtObjectDesc {
      uint32_t bucketId;
      uint32_t vboId;
      uint32_t firstPrimitive : 24;
      uint32_t bits : 8;
      };

    void notifyTlas(const Material& m, RtScene::Category cat) const;
    bool isUpdateRequired() const;

    void addInstance(const Tempest::Matrix4x4& pos, const Tempest::AccelerationStructure& blas, const Material& mat,
                     const StaticMesh& mesh, size_t firstIndex, size_t iboLength, Category cat, uint16_t bucketId);
    void addSkin(const Tempest::RtGeometry& geometry, Material::AlphaFunc alpha, uint32_t bucketId, uint32_t vboId);
    void updateDescriptors(const std::vector<DrawBuckets::Bucket>&           buckets,
                           const std::vector<const Tempest::StorageBuffer*>& skinVbos, bool skinDescriptorsDirty);
    void buildTlas();
    void setInGamePt(bool isInGame);

    Tempest::AccelerationStructure             tlas;

    Tempest::DescriptorArray                   tex;
    Tempest::DescriptorArray                   vbo;
    Tempest::DescriptorArray                   ibo;
    Tempest::StorageBuffer                     rtDesc;

  private:
    struct BuildBlas {
      std::vector<Tempest::RtGeometry> geom;
      std::vector<RtObjectDesc>        rtDesc;
      };

    struct Build {
      std::vector<RtObjectDesc>        rtDesc;
      std::vector<Tempest::RtInstance> inst;

      BuildBlas staticOpaque;
      BuildBlas staticAt;
      BuildBlas skinOpaque;
      BuildBlas skinAt;
      };

    void addInstance(const BuildBlas& build, Tempest::AccelerationStructure& blas, Tempest::RtInstanceFlags flags,
                     uint8_t mask = 0xFF);
    bool isSupported(Material::AlphaFunc alpha, Category cat) const;

    Build                          build;
    Tempest::AccelerationStructure blasStaticOpaque;
    Tempest::AccelerationStructure blasStaticAt;
    Tempest::AccelerationStructure blasSkinOpaque;
    Tempest::AccelerationStructure blasSkinAt;

    mutable std::atomic_bool needToUpdate = true;
    bool                     inGamePt     = false;
    size_t                   bucketCount  = 0;
  };

