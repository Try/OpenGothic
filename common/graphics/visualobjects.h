#pragma once

#include "drawclusters.h"
#include "rtscene.h"
#include "visualobject.h"

#include <Tempest/VertexBuffer>
#include <map>
#include <unordered_set>

class SceneGlobals;
class Camera;
class Landscape;
class Sky;
class AnimMesh;

class VisualObjects final {
  public:
    class Item final {
      public:
      Item()=default;
      Item(VisualObjects& owner,size_t id)
          :owner(&owner),id(id){}
      Item(Item&& obj):owner(obj.owner),id(obj.id){
        obj.owner=nullptr;
        obj.id   =0;
        }
      Item& operator=(Item&& obj) {
        std::swap(obj.owner,owner);
        std::swap(obj.id,   id);
        return *this;
        }
      ~Item() {
        if(owner)
          owner->free(this->id);
        }

      bool     isEmpty() const { return owner==nullptr; }

      void     setObjMatrix(const Tempest::Matrix4x4& mt);
      void     setAsGhost  (bool g);
      void     setFatness  (float f);
      void     setWind     (zenkit::AnimationType m, float intensity);
      void     startMMAnim (std::string_view anim, float intensity, uint64_t timeUntil);

      const Material&    material() const;
      const Bounds&      bounds()   const;
      Tempest::Matrix4x4 position() const;
      const StaticMesh*  mesh()     const;
      std::pair<uint32_t,uint32_t> meshSlice() const;

      private:
      VisualObjects* owner = nullptr;
      size_t         id    = 0;
      };

    VisualObjects(const SceneGlobals& globals, const std::pair<Tempest::Vec3, Tempest::Vec3>& bbox);
    ~VisualObjects();

    Item   get(const StaticMesh& mesh, const Material& mat, size_t iboOffset, size_t iboLength, bool staticDraw);
    Item   get(const AnimMesh& mesh,   const Material& mat, size_t iboOff, size_t iboLen, const InstanceStorage::Id& anim);
    Item   get(const StaticMesh& mesh, const Material& mat, size_t iboOff, size_t iboLen,
               const PackedMesh::Cluster* cluster, const uint32_t* bvhData, const PackedMesh::ClasRoot* clasRoot,
               size_t clasRootNum, DrawCommands::Type type);

    InstanceStorage::Id alloc(size_t size);
    bool                realloc(InstanceStorage::Id& id, size_t size);
    auto                instanceSsbo() const -> const Tempest::StorageBuffer&;

    const DrawClusters& clusters()     const { return clustersMem; }
    const DrawCommands& drawCommands() const { return drawCmd; }
    const DrawBuckets&  drawBuckets()  const { return bucketsMem; };

    auto landscapeBvh() const -> const Tempest::StorageBuffer& { return swTlasGpu; }
    void preFrameUpdate ();
    void prepareGlobals (Tempest::Encoder<Tempest::CommandBuffer>& cmd, uint8_t fId);
    void postFrameupdate();

    void visibilityPass (Tempest::Encoder<Tempest::CommandBuffer>& cmd, int pass);
    void visibilityVsm  (Tempest::Encoder<Tempest::CommandBuffer>& cmd);

    void drawTranslucent(Tempest::Encoder<Tempest::CommandBuffer>& cmd);
    void drawWater      (Tempest::Encoder<Tempest::CommandBuffer>& cmd);
    void drawGBuffer    (Tempest::Encoder<Tempest::CommandBuffer>& cmd);
    void drawPtGBuffer  (Tempest::Encoder<Tempest::CommandBuffer>& cmd);
    void drawShadow     (Tempest::Encoder<Tempest::CommandBuffer>& cmd, int layer);
    void drawVsm        (Tempest::Encoder<Tempest::CommandBuffer>& cmd);
    void drawHiZ        (Tempest::Encoder<Tempest::CommandBuffer>& cmd);

    void updateRtScene(RtScene& out, bool inGamePt);
    void prepareRtDynamics(float range, bool resetHistory);
    void dispatchRtSkinning(Tempest::Encoder<Tempest::CommandBuffer>& cmd);

    void dbgClusters(Tempest::Painter& p, Tempest::Vec2 wsz);

  private:
    struct InstanceDesc;
    struct MorphDesc;
    struct MorphData;

    struct RtSkin {
      std::vector<size_t>                      objects;
      Tempest::VertexBuffer<Resources::Vertex> vertices[2];
      uint32_t                                 skinId     = uint32_t(-1);
      uint32_t                                 instanceId = uint32_t(-1);
      uint8_t                                  current    = 0;
      };

    void     allocateRtSkin(RtSkin& skin, size_t vertexCount);
    void     releaseRtSkin(RtSkin& skin);
    void     registerRtDynamic(size_t id);
    void     unregisterRtDynamic(size_t id);
    void     preFrameUpdateWind();
    void     preFrameUpdateMorph();

    size_t   implAlloc();
    void     free(size_t id);

    uint32_t clusterId(const PackedMesh::Cluster* cx, size_t firstMeshlet, size_t meshletCount, uint16_t bucketId, uint16_t commandId);
    uint32_t clusterId(const DrawBuckets::Bucket& bucket, size_t firstMeshlet, size_t meshletCount, uint16_t bucketId, uint16_t commandId);

    void     startMMAnim(size_t i, std::string_view animName, float intensity, uint64_t timeUntil);
    void     setAsGhost(size_t i, bool g);

    void     updateInstance(size_t id, Tempest::Matrix4x4* pos = nullptr);
    void     invalidateRt(const VisualObject& obj);

    void     dbgDraw(Tempest::Painter& p, Tempest::Vec2 wsz, const Camera& cam, const DrawClusters::Cluster& cx);
    void     dbgDrawBBox(Tempest::Painter& p, Tempest::Vec2 wsz, const Camera& cam, const DrawClusters::Cluster& c);

    const SceneGlobals&        scene;

    InstanceStorage            instanceMem;
    DrawBuckets                bucketsMem;
    DrawClusters               clustersMem;
    DrawCommands               drawCmd;

    struct TlasLeaf {
      Tempest::Vec3 centroid, bbmin, bbmax;
      uint32_t      root;
      };

    uint32_t               buildTlas(TlasLeaf* leaves, size_t count);
    std::vector<uint32_t>  clasData;
    std::vector<TlasLeaf>  tlasLeaves;
    Tempest::StorageBuffer swTlasGpu;
    bool                   tlasDirty = false;

    std::vector<VisualObject>  objects;
    std::unordered_set<size_t> objectsWind;
    std::unordered_set<size_t> objectsMorph;
    std::unordered_set<size_t> objectsFree;

    std::vector<size_t>            rtMovables;
    std::vector<RtScene::SkinPart> deformableParts;

    // Group parts by pose for BLAS construction. Only submeshes of the same mesh can share vertices.
    std::map<std::pair<uint32_t, const AnimMesh*>, RtSkin> rtSkins;
    std::map<size_t, RtSkin>                               rtMorphs;
    std::vector<size_t>                                    rtFarMorphs;
    std::vector<const Tempest::StorageBuffer*>             skinVbos;
    std::vector<uint32_t>                                  freeSkinIds;
    bool                                                   trackRtDynamics      = false;
    bool                                                   skinDescriptorsDirty = false;

    friend class Item;
  };
