#pragma once

#include <Tempest/AccelerationStructure>
#include <Tempest/DescriptorArray>
#include <Tempest/StorageBuffer>
#include <atomic>
#include <span>
#include <vector>

#include "drawbuckets.h"

struct VisualObject;

class RtScene {
  public:
    struct SkinPart {
      uint32_t            poseId    = 0;
      uint32_t            bucketId  = 0;
      uint32_t            vboId     = 0;
      uint32_t            prevVboId = uint32_t(-1);
      Tempest::RtGeometry geometry;
      };

    struct Input {
      const std::vector<VisualObject>&               objects;
      std::span<const size_t>                        movables;
      std::span<const DrawBuckets::Bucket>           buckets;
      std::span<const SkinPart>                      skins;
      std::span<const Tempest::StorageBuffer* const> skinVbos;
      std::span<const size_t>                        farMorphs;
      bool                                           skinDescriptorsDirty = false;
      };

    void invalidateLandscape() const;
    void invalidateStatic() const;
    void update(const Input& input, bool inGamePt);

    Tempest::AccelerationStructure tlas;
    Tempest::DescriptorArray       tex;
    Tempest::DescriptorArray       vbo;
    Tempest::DescriptorArray       ibo;
    Tempest::StorageBuffer         rtDesc;

  private:
    enum CullMask : uint8_t {
      CM_Opaque      = 0x1,
      CM_Transparent = 0x2,
      CM_Water       = 0x4,
      CM_Unknown     = 0x80,
      };

    struct RtObjectDesc {
      uint32_t bucketId;
      uint32_t vboId;
      uint32_t prevVboId;
      uint32_t firstPrimitive : 24;
      uint32_t bits : 8;
      };
    static_assert(sizeof(RtObjectDesc) == 4 * sizeof(uint32_t));

    // A single BLAS instance can have one descriptor per geometry.
    struct Counts {
      size_t instances   = 0;
      size_t descriptors = 0;
      };

    class InstancesList {
      public:
        uint32_t   addInstance(const Tempest::RtInstance& instance, std::span<const RtObjectDesc> desc);
        Counts counts() const;
        void   truncate(Counts end);
        void   setInstancePosition(uint32_t instanceId, const Tempest::Matrix4x4& pos);

        const auto& descriptors() const { return rtDesc; }
        const auto& objects()     const { return instances; }

      private:
        std::vector<RtObjectDesc>        rtDesc;
        std::vector<Tempest::RtInstance> instances;
      };

    struct BuildBlas {
      Tempest::AccelerationStructure   blas;
      std::vector<Tempest::RtGeometry> geom;
      std::vector<RtObjectDesc>        rtDesc;

      void addGeometry(const Tempest::RtGeometry& geometry, const RtObjectDesc& desc);
      void build(InstancesList& list, Tempest::RtInstanceFlags flags, uint8_t mask);
      };

    struct Part {
      BuildBlas opaque;
      BuildBlas at;

      void addGeometry(const Tempest::RtGeometry& geometry, const RtObjectDesc& desc, Material::AlphaFunc alpha);
      void buildBlas(InstancesList& list, uint8_t opaqueMask, uint8_t atMask);
      };

    static RtObjectDesc makeDesc(uint32_t bucketId, uint32_t vboId, size_t firstIndex, Material::AlphaFunc alpha,
                                 uint32_t prevVboId = uint32_t(-1));
    void addMesh(const VisualObject& obj, const DrawBuckets::Bucket& bucket);
    void updateLandscape(const Input& input);
    void updateStatic(const Input& input);
    void updateDynamic(const Input& input);
    void updateDescriptors(const Input& input);
    void buildTlas();

    InstancesList instances;
    Counts        landscapeEnd;
    Counts        staticEnd;
    Part          landscape;
    Part          skins;
    BuildBlas     morphWater;
    BuildBlas     morphOther;

    mutable std::atomic_bool landscapeDirty = true;
    mutable std::atomic_bool staticDirty    = true;
    bool                     inGamePt       = false;
    size_t                   bucketCount    = 0;

    public:
    void setInstancePosition(uint32_t rtInstanceId, Tempest::Matrix4x4 pos);

  };
