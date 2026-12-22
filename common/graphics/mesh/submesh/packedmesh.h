#pragma once

#include <zenkit/Mesh.hh>
#include <zenkit/MultiResolutionMesh.hh>
#include <zenkit/SoftSkinMesh.hh>
#include <zenkit/Material.hh>

#include <Tempest/Vec>
#include <utility>

#include "resources.h"

class Bounds;

class PackedMesh {
  public:
    using Vertex        = Resources::Vertex;
    using VertexA       = Resources::VertexA;

    enum {
      MaxVert     = 64,
      MaxPrim     = 64,
      MaxInd      = MaxPrim * 3,
      MaxMeshlets = 16,
      };

    enum PkgType {
      PK_Visual,
      PK_VisualLnd,
      PK_VisualMorph,
      PK_Physic,
      };

    struct SubMesh final {
      zenkit::Material material;
      size_t           iboOffset = 0;
      size_t           iboLength = 0;
      size_t           bvhOffset = 0;
      size_t           bvhLength = 0;
      };

    struct Cluster final {
      Tempest::Vec3 pos;
      float         r = 0;
      };

    enum BVH_NodeType : uint32_t {
      BVH_NullNode      = 0x00000000,
      BVH_BoxNode       = 0x10000000,
      BVH_ObjNode       = 0x20000000,
      BVH_Tri1Node      = 0x30000000,
      BVH_Tri2Node      = 0x40000000,
      BVH_LightNode     = 0x50000000,
      BVH_Tri2SidedNode = 0x60000000,
      };

    struct BVHNode {
      // Payloads in order by node type
      // Box       left child, right child, next box for relocation, unused
      // Object    child, bucket ID (low 16 bits) and solid flag (bit 16), treelet length, first box for relocation
      // Triangle  UV0..UV3 packed as half2 alongside the origin and three edges
      // Two-sided triangle stores back UV0..UV2 in rmax in front vertex order.
      Tempest::Vec3 lmin; uint32_t payload0;
      Tempest::Vec3 lmax; uint32_t payload1;
      Tempest::Vec3 rmin; uint32_t payload2;
      Tempest::Vec3 rmax; uint32_t payload3;
      };
    static_assert(sizeof(BVHNode) == 64);

    struct Leaf64 {
      Tempest::Vec3 bbmin; uint32_t ptr;
      Tempest::Vec3 bbmax; uint32_t padd0;
      };
    using UVec4 = Tempest::BasicPoint<uint32_t,4>;

    std::vector<Vertex>   vertices;
    std::vector<VertexA>  verticesA;
    std::vector<uint32_t> indices;
    std::vector<uint8_t>  indices8;

    std::vector<SubMesh>  subMeshes;
    std::vector<Cluster>  meshletBounds;
    std::vector<BVHNode>  bvhCLASSrc;
    std::vector<size_t>   bvhCLASRoot; // Untagged BVH_ObjNode offsets in bvhCLASSrc.

    std::vector<uint32_t> verticesId; // only for morph meshes
    bool                  isUsingAlphaTest = true;

    //FIXME: move into dedicated scene builder
    static void buildLandscapeBVH(std::vector<BVHNode>& nodes, const std::vector<size_t>& roots);

    PackedMesh(const zenkit::MultiResolutionMesh& mesh, PkgType type);
    PackedMesh(const zenkit::Mesh& mesh, PkgType type);
    PackedMesh(const zenkit::SoftSkinMesh& mesh);

    void debug(std::ostream &out) const;

    std::pair<Tempest::Vec3,Tempest::Vec3> bbox() const;

  private:
    Tempest::Vec3 mBbox[2];

    struct Prim {
      uint32_t primId = 0;
      uint32_t mat    = 0;
      };

    struct SkeletalData {
      Tempest::Vec3 localPositions[4] = {};
      uint8_t       boneIndices[4]    = {};
      float         weights[4]        = {};
      };

    using  Vert = std::pair<uint32_t,uint32_t>;
    struct PrimitiveHeap;
    struct Meshlet {
      Vert          vert   [MaxVert] = {};
      uint8_t       indexes[MaxInd ] = {};
      uint8_t       vertSz           = 0;
      uint8_t       indSz            = 0;
      Cluster       bounds;

      void    flush(std::vector<Vertex>& vertices,
                    std::vector<uint32_t>& indices, std::vector<uint8_t>& indices8,
                    std::vector<Cluster>& instances, const zenkit::Mesh& mesh);

      void    flush(std::vector<Vertex>& vertices, std::vector<VertexA>& verticesA,
                    std::vector<uint32_t>& indices, std::vector<uint8_t>& indices8,
                    std::vector<uint32_t>* verticesId, const std::vector<zenkit::Vec3>& vbo,
                    const std::vector<zenkit::MeshWedge>& wedgeList,
                    const std::vector<SkeletalData>* skeletal);
      bool    validate() const;

      bool    insert(const Vert& a, const Vert& b, const Vert& c);
      void    clear();
      void    updateBounds(const zenkit::Mesh& mesh);
      void    updateBounds(const zenkit::MultiResolutionMesh& mesh);
      void    updateBounds(const std::vector<zenkit::Vec3>& vbo);
      bool    canMerge(const Meshlet& other) const;
      bool    hasIntersection(const Meshlet& other) const;
      float   qDistance(const Meshlet& other) const;
      void    merge(const Meshlet& other);
      };

    struct HalfEdge {
      float         sah  = 0;
      uint32_t      iMax = 0;
      uint32_t      iMin = 0;
      uint32_t      iOpp = 0;
      uint32_t      prim = 0;
      bool          wnd  = false;
      };

    struct Fragment {
      Tempest::Vec3 centroid;
      Tempest::Vec3 bbmin, bbmax;

      uint32_t      ibo[4] = {};
      uint32_t      prim0 = 0;
      uint32_t      prim1 = 0xFFFFFFFF;
      bool          twoSided = false;
      };

    struct Block {
      Tempest::Vec3 bbmin;
      Tempest::Vec3 bbmax;
      Fragment*     frag = nullptr;
      size_t        size = 0;
      };

    bool   addTriangle(Meshlet& dest, const zenkit::Mesh* mesh, const zenkit::SubMesh* proto_mesh, size_t id);

    void   packPhysics(const zenkit::Mesh& mesh, PkgType type);

    // bvh
    static void quadAddPrim(Fragment& f, const zenkit::Mesh& shp, uint32_t prim0, uint32_t prim1, uint32_t iMin, uint32_t iMax);
    static auto packQuads(const zenkit::Mesh& mesh, const Prim* prim, size_t count) -> std::vector<Fragment>;

    static auto findNodeSplit(const Fragment* frag, size_t size, const bool useSah) -> std::pair<uint32_t, float>;
    static auto findNodeSplitSah(Fragment* frag, size_t size) -> std::pair<uint32_t, bool>;
    static void packBlocks(Block* out, uint32_t& outSz, uint8_t destSz, Fragment* frag, size_t size);
    static void computeBbox(Tempest::Vec3& bbmin, Tempest::Vec3& bbmax, const Fragment* frag, size_t size);
    void        packCLAS(const zenkit::Mesh& mesh, uint32_t material, Fragment* frag, size_t size);

    static uint32_t packBVH2(const zenkit::Mesh* mesh, std::vector<BVHNode>& nodes, Fragment* frag, size_t size,
                             size_t base);

    //
    void   packMeshletsLnd(const zenkit::Mesh& mesh, bool buildClas);
    void   packMeshletsObj(const zenkit::MultiResolutionMesh& mesh, PkgType type,
                           const std::vector<SkeletalData>* skeletal);

    std::vector<Meshlet> buildMeshlets(const zenkit::Mesh* mesh, const zenkit::SubMesh* proto_mesh,
                                       PrimitiveHeap& heap, std::vector<bool>& used);

    void   computeBbox();

    void   dbgUtilization(const std::vector<Meshlet>& meshlets);
    void   dbgMeshlets(const zenkit::Mesh& mesh, const std::vector<Meshlet*>& meshlets);
  };

