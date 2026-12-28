#include "packedmesh.h"
#include "bvhpartition.h"

#include <Tempest/Application>
#include <Tempest/Log>
#include <array>
#include <bit>
#include <cstring>
#include <cassert>
#include <fstream>
#include <algorithm>

#include "game/compatibility/phoenix.h"
#include "graphics/shaders.h"

using namespace Tempest;

static uint32_t packHalf(float value) {
  const uint32_t bits = std::bit_cast<uint32_t>(value);
  const uint32_t sign = (bits >> 16) & 0x8000u;
  const uint32_t mag  = bits & 0x7FFFFFFFu;
  if(mag >= 0x47800000u)
    return sign | 0x7C00u;
  if(mag < 0x38800000u) {
    // At 0.5 the float mantissa step matches the half subnormal step.
    const float rounded = std::bit_cast<float>(mag) + 0.5f;
    return sign | (std::bit_cast<uint32_t>(rounded) - 0x3F000000u);
    }
  return sign | ((mag - 0x38000000u + 0xFFFu + ((mag >> 13) & 1u)) >> 13);
  }

static uint32_t packHalf2x16(zenkit::Vec2 v) {
  return packHalf(v.x) | (packHalf(v.y) << 16);
  }

static uint64_t mkUInt64(uint32_t a, uint32_t b) {
  return (uint64_t(a)<<32) | uint64_t(b);
  };

static bool isVisuallySame(const zenkit::Material& a, const zenkit::Material& b) {
  return
          // a.name                         == b.name && // mat name
    a.group                        == b.group &&
    a.color                        == b.color &&
    a.smooth_angle                 == b.smooth_angle &&
    a.texture                      == b.texture &&
    a.texture_scale                == b.texture_scale &&
    a.texture_anim_fps             == b.texture_anim_fps &&
    a.texture_anim_map_mode        == b.texture_anim_map_mode &&
    a.texture_anim_map_dir         == b.texture_anim_map_dir &&
    // a.disable_collision            == b.disable_collision &&
    // a.disable_lightmap             == b.disable_lightmap &&
    // a.dont_collapse                == b.dont_collapse &&
    a.detail_object                == b.detail_object &&
    a.detail_object_scale          == b.detail_object_scale &&
    a.force_occluder               == b.force_occluder &&
    a.environment_mapping          == b.environment_mapping &&
    a.environment_mapping_strength == b.environment_mapping_strength &&
    a.wave_mode                    == b.wave_mode &&
    a.wave_speed                   == b.wave_speed &&
    a.wave_max_amplitude           == b.wave_max_amplitude &&
    a.wave_grid_size               == b.wave_grid_size &&
    a.ignore_sun                   == b.ignore_sun &&
    // a.alpha_func                   == b.alpha_func &&
    a.default_mapping              == b.default_mapping;
  }

static float areaOf(const Vec3 sz) {
  return 2*(sz.x*sz.y + sz.x*sz.z + sz.y*sz.z);
  }

struct PackedMesh::ClasPacket {
  // Temporary tree only: 12-bit node index, two flag bytes, 4-bit node type.
  static constexpr uint32_t IndexMask = 0xFFFu;
  static constexpr uint32_t MaxElements = 512 / sizeof(Tempest::IVec4);

  const PackedMesh::BVHNode* src;
  BVHNode                    boxes[3];
  Tempest::IVec4             vectors[MaxElements];
  uint32_t                   triangles[MaxElements * 4];
  uint32_t                   numBoxes = 0, numVectors = 0, numTriangles = 0;

  uint32_t size() const {
    return 1 + 4 * numBoxes + (numTriangles + 3) / 4 + numVectors;
    }

  uint32_t addVector(const Tempest::IVec4& v) {
    for(uint32_t i = 0; i < numVectors; ++i)
      if(vectors[i] == v)
        return i;
    if(numVectors == MaxElements)
      return 0;
    vectors[numVectors] = v;
    return numVectors++;
    }

  bool collect(uint32_t ptr) {
    const auto  type = ptr & 0xF0000000u;
    const auto& n    = src[ptr & IndexMask];
    if(type == PackedMesh::BVH_BoxNode)
      return collect(n.payload0) && collect(n.payload1);

    const auto v = std::bit_cast<std::array<Tempest::IVec4, 4>>(n);
    const auto a = addVector(v[0]);
    const auto b = addVector(v[1]);
    const auto c = addVector(v[2]);
    if(numTriangles + 2 > MaxElements * 4)
      return false;
    const uint32_t flags = ptr >> 12;
    triangles[numTriangles++] = a | (b << 8) | (c << 16) | (flags << 24);
    if(type == PackedMesh::BVH_Tri2Node) {
      const auto d = addVector(v[3]);
      triangles[numTriangles++] = a | (c << 8) | (d << 16) | ((flags >> 8) << 24);
      }
    return size() <= MaxElements;
    }

  uint32_t build(uint32_t ptr, uint32_t depth) {
    const auto& n = src[ptr & IndexMask];
    if(depth < 2 && (ptr & 0xF0000000u) == PackedMesh::BVH_BoxNode) {
      // Collapse overlapping children when both cover most of their parent's area.
      auto area = [](Vec3 d) { return d.x*d.y + d.y*d.z + d.z*d.x; };
      const Vec3 lo(std::min(n.lmin.x, n.rmin.x), std::min(n.lmin.y, n.rmin.y), std::min(n.lmin.z, n.rmin.z));
      const Vec3 hi(std::max(n.lmax.x, n.rmax.x), std::max(n.lmax.y, n.rmax.y), std::max(n.lmax.z, n.rmax.z));
      if(area(n.lmax-n.lmin) + area(n.rmax-n.rmin) < 1.5f * area(hi-lo)) {
        const auto i   = numBoxes++;
        auto&      box = boxes[i];
        box            = n;
        box.payload0   = build(n.payload0, depth + 1);
        if(box.payload0 == 0)
          return 0;
        box.payload1 = build(n.payload1, depth + 1);
        if(box.payload1 == 0)
          return 0;
        return PackedMesh::BVH_BoxNode | (1 + 4 * i);
        }
      }

    const auto first = numTriangles;
    if(!collect(ptr))
      return 0;
    return PackedMesh::BVH_Tri1Node | ((numTriangles - first) << 8) | first;
    }

  void emit(std::vector<uint32_t>& dst, uint32_t root) const {
    // Header, boxes, padded triangle words, then origin/edge vectors.
    uint32_t packet[MaxElements * 4] = {};
    const auto tri = 4 + 16 * numBoxes;
    const auto vec = (tri + numTriangles + 3) / 4;
    auto relocate = [tri](uint32_t ptr) {
      // Box slots are relocated on upload. Triangle runs use packet-relative words.
      return (ptr & 0xF0000000u) == BVH_BoxNode ? ptr : ptr + tri;
      };

    packet[0] = relocate(root);
    for(uint32_t i=0; i<numBoxes; ++i) {
      auto box     = boxes[i];
      box.payload0 = relocate(box.payload0);
      box.payload1 = relocate(box.payload1);
      std::memcpy(packet + 4 + 16 * i, &box, sizeof(box));
      }
    for(uint32_t i=0; i<numTriangles; ++i)
      packet[tri + i] = triangles[i] + vec * 0x00010101u;
    std::memcpy(packet + vec * 4, vectors, numVectors * sizeof(Tempest::IVec4));

    const auto base = dst.size();
    dst.resize(base + size() * 4);
    std::memcpy(dst.data() + base, packet, size() * sizeof(Tempest::IVec4));
    }
  };

struct PackedMesh::PrimitiveHeap {
  using value_type = std::pair<uint64_t,uint32_t>;
  using iterator   = std::vector<value_type>::iterator;

  std::vector<std::pair<uint64_t,uint32_t>>  data;

  void   reserve(size_t n) { data.reserve(n*3); }

  void   clear() { data.clear();        }
  size_t size()  { return data.size();  }
  bool   empty() { return data.empty(); }

  void   push_back(const value_type& v) { data.push_back(v); }

  void   sort() {
    std::sort(data.begin(), data.end(), [](const value_type& l, const value_type& r){
      return l.first<r.first;
      });
    }

  iterator begin() { return data.begin(); }
  iterator end()   { return data.end();   }

  iterator erase(iterator& i) {
    return data.erase(i);
    }

  std::pair<iterator,iterator> equal_range(uint64_t v) {
    auto l = std::lower_bound(data.begin(), data.end(), v, [](const value_type& x, uint64_t v){
      return x.first<v;
      });
    auto r = l; ++r;
    while(r!=data.end()) {
      if(r->first>v)
        break;
      ++r;
      }
    return std::make_pair(l,r);
    }
  };

void PackedMesh::Meshlet::flush(std::vector<Vertex>& vertices,
                                std::vector<uint32_t>& indices,
                                std::vector<uint8_t>& indices8,
                                std::vector<Cluster>& instances,
                                const zenkit::Mesh& mesh) {
  if(indSz==0)
    return;

  if(!validate())
    return;

  instances.push_back(bounds);

  auto& vbo = mesh.vertices;  // xyz
  auto& uv  = mesh.features;  // uv, normal

  size_t vboSz = vertices.size();
  vertices.resize(vboSz + MaxVert);
  for(size_t i=0; i<vertSz; ++i) {
    Vertex vx = {};
    auto& v     = uv [vert[i].second];

    vx.pos[0]  = vbo[vert[i].first].x;
    vx.pos[1]  = vbo[vert[i].first].y;
    vx.pos[2]  = vbo[vert[i].first].z;
    vx.norm[0] = v.normal.x;
    vx.norm[1] = v.normal.y;
    vx.norm[2] = v.normal.z;
    vx.uv[0]   = v.texture.x;
    vx.uv[1]   = v.texture.y;
    vx.color   = 0xFFFFFFFF;
    vertices[vboSz+i] = vx;
    }
  for(size_t i=vertSz; i<MaxVert; ++i) {
    Vertex vx = {};
    vertices[vboSz+i] = vx;
    }

  size_t iboSz  = indices.size();
  indices.resize(iboSz + MaxInd);
  for(size_t i=0; i<indSz; ++i) {
    indices[iboSz+i] = uint32_t(vboSz)+indexes[i];
    }
  for(size_t i=indSz; i<MaxInd; ++i) {
    // padd with degenerated triangles
    indices[iboSz+i] = uint32_t(vboSz+indSz/3);
    }

  if(Shaders::options().doMeshShading || true) {
    size_t iboSz8 = indices8.size();
    indices8.resize(iboSz8 + MaxPrim*4);
    for(size_t i=0; i<indSz; i+=3) {
      size_t at = iboSz8 + (i/3)*4;
      indices8[at+0] = indexes[i+0];
      indices8[at+1] = indexes[i+1];
      indices8[at+2] = indexes[i+2];
      indices8[at+3] = 0;
      }
    if(indSz+1<MaxInd) {
      size_t at = iboSz8 + MaxPrim*4 - 4;
      indices8[at+0] = indexes[0];
      indices8[at+1] = indexes[0];
      indices8[at+2] = indSz/3;
      indices8[at+3] = vertSz;
      }
    }
  }

void PackedMesh::Meshlet::flush(std::vector<Vertex>& vertices, std::vector<VertexA>& verticesA,
                                std::vector<uint32_t>& indices, std::vector<uint8_t>& indices8,
                                std::vector<uint32_t>* verticesId,
                                const std::vector<zenkit::Vec3>& vboList,
                                const std::vector<zenkit::MeshWedge>& wedgeList,
                                const std::vector<SkeletalData>* skeletal) {
  if(indSz==0)
    return;

  auto& vbo = vboList;    // xyz
  auto& uv  = wedgeList;  // uv, normal

  size_t vboSz  = 0;
  size_t iboSz  = indices.size();

  if(skeletal==nullptr) {
    vboSz = vertices.size();
    vertices.resize(vboSz+MaxVert);
    } else {
    vboSz = verticesA.size();
    verticesA.resize(vboSz+MaxVert);
    }

  indices.resize(iboSz + MaxInd);

  if(verticesId!=nullptr)
    verticesId->resize(vboSz+MaxVert);

  if(skeletal==nullptr) {
    for(size_t i=0; i<vertSz; ++i) {
      Vertex vx = {};
      auto& v     = uv [vert[i].second];
      vx.pos[0]   = vbo[vert[i].first].x;
      vx.pos[1]   = vbo[vert[i].first].y;
      vx.pos[2]   = vbo[vert[i].first].z;
      vx.norm[0] = v.normal.x;
      vx.norm[1] = v.normal.y;
      vx.norm[2] = v.normal.z;
      vx.uv[0]   = v.texture.x;
      vx.uv[1]   = v.texture.y;
      vx.color    = 0xFFFFFFFF;
      vertices[vboSz+i]   = vx;
      if(verticesId!=nullptr)
        (*verticesId)[vboSz+i] = vert[i].first;
      }
    for(size_t i=vertSz; i<MaxVert; ++i) {
      Vertex vx = {};
      vertices[vboSz+i] = vx;
      if(verticesId!=nullptr)
        (*verticesId)[vboSz+i] = uint32_t(-1);
      }
    } else {
    auto& sk = *skeletal;
    for(size_t i=0; i<vertSz; ++i) {
      VertexA vx = {};
      auto& v    = uv [vert[i].second];
      vx.norm[0] = v.normal.x;
      vx.norm[1] = v.normal.y;
      vx.norm[2] = v.normal.z;
      vx.uv[0]   = v.texture.x;
      vx.uv[1]   = v.texture.y;
      vx.color   = 0xFFFFFFFF;
      for(int r=0; r<4; ++r) {
        vx.pos    [r][0] = sk[vert[i].first].localPositions[r].x;
        vx.pos    [r][1] = sk[vert[i].first].localPositions[r].y;
        vx.pos    [r][2] = sk[vert[i].first].localPositions[r].z;
        vx.boneId [r]    = sk[vert[i].first].boneIndices[r];
        vx.weights[r]    = sk[vert[i].first].weights[r];
        }
      verticesA[vboSz+i]  = vx;
      }
    for(size_t i=vertSz; i<MaxVert; ++i) {
      VertexA vx = {};
      verticesA[vboSz+i] = vx;
      }
    }

  for(size_t i=0; i<indSz; ++i) {
    indices[iboSz+i] = uint32_t(vboSz)+indexes[i];
    }
  for(size_t i=indSz; i<MaxInd; ++i) {
    // padd with degenerated triangles
    indices[iboSz+i] = uint32_t(vboSz+indSz/3);
    }

  if(Shaders::options().doMeshShading || true) {
    size_t iboSz8 = indices8.size();
    indices8.resize(iboSz8 + MaxPrim*4);
    for(size_t i=0; i<indSz; i+=3) {
      size_t at = iboSz8 + (i/3)*4;
      indices8[at+0] = indexes[i+0];
      indices8[at+1] = indexes[i+1];
      indices8[at+2] = indexes[i+2];
      indices8[at+3] = 0;
      }
    if(indSz+1<MaxInd) {
      size_t at = iboSz8 + MaxPrim*4 - 4;
      indices8[at+0] = indexes[0];
      indices8[at+1] = indexes[0];
      indices8[at+2] = indSz/3;
      indices8[at+3] = vertSz;
      }
    }
  }

bool PackedMesh::Meshlet::validate() const {
  return true;
  /*
  // debug code
  for(int i=0; i<indSz; ++i) {
    for(int r=i+1; r<indSz; ++r) {
      if(indexes[i]==indexes[r])
        return true;
      }
    }
  return false;
  */
  }

bool PackedMesh::Meshlet::insert(const Vert& a, const Vert& b, const Vert& c) {
  if(indSz+3>MaxInd)
    return false;

  uint8_t ea = MaxVert, eb = MaxVert, ec = MaxVert;
  for(uint8_t i=0; i<vertSz; ++i) {
    if(vert[i]==a)
      ea = i;
    if(vert[i]==b)
      eb = i;
    if(vert[i]==c)
      ec = i;
    }

  uint8_t vSz = vertSz;
  if(ea==MaxVert) {
    ea = vSz;
    ++vSz;
    }
  if(eb==MaxVert) {
    eb = vSz;
    ++vSz;
    }
  if(ec==MaxVert) {
    ec = vSz;
    ++vSz;
    }

  if(vSz>MaxVert)
    return false;

  if(vSz==vertSz) {
    for(size_t i=0; i<indSz; i+=3) {
      if(indexes[i+0]==ea && indexes[i+1]==eb && indexes[i+2]==ec) {
        // duplicant?
        return true;
        }
      }
    }

  indexes[indSz+0] = ea;
  indexes[indSz+1] = eb;
  indexes[indSz+2] = ec;
  indSz            = uint8_t(indSz+3u);

  vert[ea] = a;
  vert[eb] = b;
  vert[ec] = c;
  vertSz   = vSz;

  return true;
  }

void PackedMesh::Meshlet::clear() {
  vertSz = 0;
  indSz  = 0;
  }

void PackedMesh::Meshlet::updateBounds(const zenkit::Mesh& mesh) {
  updateBounds(mesh.vertices);
  }

void PackedMesh::Meshlet::updateBounds(const zenkit::MultiResolutionMesh& mesh) {
  updateBounds(mesh.positions);
  }

void PackedMesh::Meshlet::updateBounds(const std::vector<zenkit::Vec3>& vbo) {
  float dim = 0;
  for(size_t i=0; i<vertSz; ++i)
    for(size_t r=i+1; r<vertSz; ++r) {
      auto a = vbo[vert[i].first];
      auto b = vbo[vert[r].first];
      a.x -= b.x;
      a.y -= b.y;
      a.z -= b.z;
      float d = a.x*a.x + a.y*a.y + a.z*a.z;
      if(dim<d) {
        bounds.pos = Vec3(b.x,b.y,b.z)+Vec3(a.x,a.y,a.z)*0.5f;
        dim = d;
        }
      }
  bounds.r = 0;
  for(size_t i=0; i<vertSz; ++i) {
    auto a = vbo[vert[i].first];
    a.x -= bounds.pos.x;
    a.y -= bounds.pos.y;
    a.z -= bounds.pos.z;
    float d = (a.x*a.x + a.y*a.y + a.z*a.z);
    if(bounds.r<d)
      bounds.r = d;
    }
  bounds.r = std::sqrt(bounds.r);
  }

bool PackedMesh::Meshlet::canMerge(const Meshlet& other) const {
  if(vertSz+other.vertSz>MaxVert)
    return false;
  if(indSz+other.indSz>MaxInd)
    return false;
  return true;
  }

bool PackedMesh::Meshlet::hasIntersection(const Meshlet& other) const {
  return (bounds.pos-other.bounds.pos).quadLength() < std::pow(bounds.r+other.bounds.r,2.f);
  }

float PackedMesh::Meshlet::qDistance(const Meshlet& other) const {
  return (bounds.pos-other.bounds.pos).quadLength();
  }

void PackedMesh::Meshlet::merge(const Meshlet& other) {
  for(uint8_t i=0; i<other.indSz; ++i) {
    uint8_t index  = uint8_t(vertSz+other.indexes[i]);
    indexes[indSz] = index;
    vert[index]    = other.vert[other.indexes[i]];
    ++indSz;
    }
  vertSz = uint8_t(vertSz+other.vertSz);
  }


PackedMesh::PackedMesh(const zenkit::Mesh& mesh, PkgType type) {
  if(type==PK_VisualLnd || type==PK_Visual) {
    const bool buildClas = (type == PK_VisualLnd && (Shaders::options().doSoftwareRT || Shaders::isGi3Supported()));
    packMeshletsLnd(mesh, buildClas);
    computeBbox();
    return;
    }

  if(type==PK_Physic) {
    packPhysics(mesh,type);
    return;
    }
  }

PackedMesh::PackedMesh(const zenkit::MultiResolutionMesh& mesh, PkgType type) {
  subMeshes.resize(mesh.sub_meshes.size());
  /* NOTE: some mods do have corrupted content description,
   * using alpha_test==0, for some of vegetation
   */
  isUsingAlphaTest = true || mesh.alpha_test;
  {
  auto bbox = mesh.bbox;
  mBbox[0] = Vec3(bbox.min.x,bbox.min.y,bbox.min.z);
  mBbox[1] = Vec3(bbox.max.x,bbox.max.y,bbox.max.z);
  }

  packMeshletsObj(mesh,type,nullptr);
  }

PackedMesh::PackedMesh(const zenkit::SoftSkinMesh& skinned) {
  auto& mesh = skinned.mesh;
  subMeshes.resize(mesh.sub_meshes.size());
  {
    auto bbox = phoenix_compat::get_total_aabb(skinned);
    mBbox[0] = Vec3(bbox.min.x,bbox.min.y,bbox.min.z);
    mBbox[1] = Vec3(bbox.max.x,bbox.max.y,bbox.max.z);
  }

  std::vector<SkeletalData> vertices(mesh.positions.size());
  // Extract weights and local positions
  auto& stream = skinned.weights;
  for(size_t i=0; i<stream.size() && i<vertices.size(); ++i) {
    auto& vert = vertices[i];
    auto& wx   = stream[i];

    for(size_t j=0; j<wx.size(); j++) {
      auto& weight = wx[j];
      vert.boneIndices[j]    = weight.node_index;
      vert.localPositions[j] = {weight.position.x, weight.position.y, weight.position.z};
      vert.weights[j]        = weight.weight;
      }
    // MODS: renormalize weights. Found issue with not 1.0 summ in gold-remaster mod.
    const float sum = (vert.weights[0] + vert.weights[1] + vert.weights[2] + vert.weights[3]);
    if(sum>std::numeric_limits<float>::min()) {
      vert.weights[0] /= sum;
      vert.weights[1] /= sum;
      vert.weights[2] /= sum;
      vert.weights[3] /= sum;
      }
    }

  packMeshletsObj(mesh,PK_Visual,&vertices);
  }

void PackedMesh::packPhysics(const zenkit::Mesh& mesh, PkgType type) {
  auto& vbo = mesh.vertices;
  auto& ibo = mesh.polygons.vertex_indices;
  vertices.reserve(vbo.size());

  auto& mid = mesh.polygons.material_indices;
  auto& mat = mesh.materials;

  std::vector<Prim> prim;
  prim.reserve(mid.size());
  for(size_t i=0; i<mid.size(); ++i) {
    auto& m = mat[mid[i]];
    if(m.disable_collision)
      continue;
    Prim p;
    p.primId = uint32_t(i*3);
    if(m.name.find(':')==std::string::npos) {
      // unnamed materials - can merge them
      p.mat   = uint8_t(m.group);
      } else {
      // offset named materials
      p.mat   = uint32_t(zenkit::MaterialGroup::NONE) + mid[i];
      }
    prim.push_back(p);
    }

  std::sort(prim.begin(), prim.end(), [](const Prim& a, const Prim& b){
    return std::tie(a.mat) < std::tie(b.mat);
    });

  std::unordered_map<uint32_t,size_t> icache;
  icache.rehash(size_t(std::sqrt(ibo.size())));

  indices.reserve(ibo.size());
  for(size_t i=0; i<prim.size();) {
    const auto mId = prim[i].mat;

    SubMesh sub;
    sub.iboOffset = indices.size();

    if(mId < size_t(zenkit::MaterialGroup::NONE)) {
      sub.material.name  = "";
      sub.material.group = zenkit::MaterialGroup(mId);
      } else {
      auto& m = mat[mId-size_t(zenkit::MaterialGroup::NONE)];
      sub.material.name  = m.name;
      sub.material.group = m.group;
      }

    for(; i<prim.size() && prim[i].mat==mId; ++i) {
      auto pr = prim[i].primId;
      for(size_t r=0; r<3; ++r) {
        uint32_t index = ibo[pr+r];
        auto     rx    = icache.find(index);
        if(rx!=icache.end()) {
          indices.push_back(uint32_t(rx->second));
          } else {
          Vertex vx = {};
          vx.pos[0] = vbo[index].x;
          vx.pos[1] = vbo[index].y;
          vx.pos[2] = vbo[index].z;

          size_t val = vertices.size();
          vertices.emplace_back(vx);
          indices.push_back(uint32_t(val));
          icache[index] = uint32_t(val);
          }
        }
      }

    sub.iboLength = indices.size()-sub.iboOffset;
    if(sub.iboLength>0)
      subMeshes.emplace_back(std::move(sub));
    }
  }

void PackedMesh::packCLAS(const zenkit::Mesh& mesh, Fragment* frag, size_t size) {
  // Limit the temporary tree before splitting it into 512-byte packets.
  if(size > 64) {
    for(auto& b : BvhPartition<Fragment>::split(frag, size))
      packCLAS(mesh, b.frag, b.size);
    return;
    }

  Vec3 lo, hi;
  BvhPartition<Fragment>::computeBbox(lo, hi, frag, size);
  std::vector<BVHNode> nodes;
  nodes.reserve(2 * size - 1);
  const auto root = packBVH2(mesh, nodes, frag, size);
  emitCLAS(nodes.data(), root, lo, hi);
  }

void PackedMesh::emitCLAS(const BVHNode* nodes, uint32_t ptr, const Vec3& lo, const Vec3& hi) {
  ClasPacket packet;
  packet.src      = nodes;
  const auto root = packet.build(ptr, 0);
  if(root != 0) {
    bvhCLASRoot.push_back({lo, hi, uint32_t(bvhData.size()), packet.size()*4, packet.numBoxes});
    packet.emit(bvhData, root);
    return;
    }

  assert((ptr & 0xF0000000u) == BVH_BoxNode);
  const auto& n = nodes[ptr & ClasPacket::IndexMask];
  emitCLAS(nodes, n.payload0, n.lmin, n.lmax);
  emitCLAS(nodes, n.payload1, n.rmin, n.rmax);
  }

void PackedMesh::quadAddPrim(Fragment& f, const zenkit::Mesh& mesh, uint32_t prim0, uint32_t prim1,
                             uint32_t iMin, uint32_t iMax) {
  auto& ibo = mesh.polygons.vertex_indices;

  f.prim0 = prim0;
  f.prim1 = prim1;

  auto i0 = ibo[prim0*3+0];
  auto i1 = ibo[prim0*3+1];
  auto i2 = ibo[prim0*3+2];
  while(i1==iMin || i1==iMax) {
    auto t = i0;
    i0 = i1;
    i1 = i2;
    i2 = t;
    }
  f.ibo[0] = i0;
  f.ibo[1] = i1;
  f.ibo[2] = i2;

  if(prim1==0xFFFFFFFF) {
    f.ibo[3] = i2;
    return;
    }

  i0 = ibo[prim1*3+0];
  i1 = ibo[prim1*3+1];
  i2 = ibo[prim1*3+2];
  while(i1==iMin || i1==iMax) {
    auto t = i0;
    i0 = i1;
    i1 = i2;
    i2 = t;
    }
  f.ibo[3] = i1;
  }

auto PackedMesh::packQuads(const zenkit::Mesh& mesh, const Prim* prim, size_t count) -> std::vector<Fragment> {
  auto pullVert = [&](const zenkit::Mesh& mesh, uint32_t i) {
    auto v = mesh.vertices[i];
    return Tempest::Vec3(v.x, v.y, v.z);
    };

  auto&       ibo  = mesh.polygons.vertex_indices;
  const auto& feat = mesh.polygons.feature_indices;
  auto&       mid  = mesh.polygons.material_indices;
  auto primitive = [prim](size_t i) { return prim ? prim[i].primId / 3u : uint32_t(i); };
  auto feature = [&](uint32_t p, uint32_t v) {
    const auto i = primitive(p)*3;
    return feat[ibo[i]==v ? i : (ibo[i+1]==v ? i+1 : i+2)];
    };

  // https://www.highperformancegraphics.org/posters23/Fast_Triangle_Pairing_for_Ray_Tracing.pdf
  std::vector<HalfEdge> edgeFrag;
  for(size_t i = 0; i < count; ++i) {
    const auto primId = primitive(i) * 3u;
    uint32_t ib[3] = {};
    ib[0] = ibo[primId+0];
    ib[1] = ibo[primId+1];
    ib[2] = ibo[primId+2];

    if(ib[0]==ib[1] || ib[0]==ib[2] || ib[1]==ib[2])
      continue;

    for(size_t r=0; r<3; ++r) {
      auto i0     = ib[(r  )  ];
      auto i1     = ib[(r+1)%3];
      auto bbox   = pullVert(mesh, i0) - pullVert(mesh, i1);
      bbox.x = std::abs(bbox.x);
      bbox.y = std::abs(bbox.y);
      bbox.z = std::abs(bbox.z);

      HalfEdge f;
      f.sah  = areaOf(bbox);
      f.iMin = std::min(i0, i1);
      f.iMax = std::max(i0, i1);
      f.iOpp = ib[(r + 2) % 3];
      f.prim = uint32_t(i);
      f.wnd  = i0==f.iMin;
      edgeFrag.push_back(f);
      }
    }

  std::sort(edgeFrag.begin(), edgeFrag.end(), [](const HalfEdge& l, const HalfEdge& r){
    return std::tie(l.sah, l.iMin, l.iMax, l.prim) > std::tie(r.sah, r.iMin, r.iMax, r.prim);
    });

  std::vector<uint8_t>  flags(count);
  std::vector<bool>     pairings(count);
  std::vector<Fragment> frag;
  // Match reversed faces before an adjacent triangle can claim either face for a quad.
  for(size_t i = 0; i < edgeFrag.size(); ++i) {
    const auto& a = edgeFrag[i];
    if(flags[a.prim]!=0 || a.iOpp < a.iMax)
      continue;
    for(size_t j = i + 1; j < edgeFrag.size(); ++j) {
      const auto& b = edgeFrag[j];
      if(a.iMin != b.iMin || a.iMax != b.iMax)
        break;
      if(flags[b.prim]!=0 || a.wnd == b.wnd || a.iOpp != b.iOpp)
        continue;
      flags[a.prim] = flags[b.prim] = Fragment::CullBackface;
      break;
      }
    }

  for(size_t i=0; i<edgeFrag.size(); ++i) {
    const auto& a = edgeFrag[i+0];
    const auto& b = (i+1<edgeFrag.size()) ? edgeFrag[i+1] : a;
    if(pairings[a.prim] || pairings[b.prim])
      continue;

    if(mid[primitive(a.prim)] != mid[primitive(b.prim)])
      continue;

    Fragment f;
    if(i+1<edgeFrag.size() && a.iMin==b.iMin && a.iMax==b.iMax) {
      if(a.iOpp==b.iOpp || a.wnd==b.wnd)
        continue;
      // A quad shares both edge UVs. Keep reversed faces separate across seams.
      if((flags[a.prim] | flags[b.prim])!=0 &&
         (feature(a.prim,a.iMin)!=feature(b.prim,a.iMin) || feature(a.prim,a.iMax)!=feature(b.prim,a.iMax)))
        continue;
      f.triangleFlags[0] = flags[a.prim];
      f.triangleFlags[1] = flags[b.prim];
      pairings[a.prim] = true;
      pairings[b.prim] = true;
      quadAddPrim(f, mesh, primitive(a.prim), primitive(b.prim), a.iMin, a.iMax);
      frag.push_back(f);
      ++i;
      continue;
      }
    }
  for(size_t i=0; i<pairings.size(); ++i) {
    if(pairings[i])
      continue;
    Fragment f;
    quadAddPrim(f, mesh, primitive(i), 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF);
    f.triangleFlags[0] = flags[i];
    frag.push_back(f);
    }

  for(auto& f:frag) {
    Vec3 bbmin = pullVert(mesh, f.ibo[0]);
    Vec3 bbmax = bbmin;
    for(size_t i=1; i<4; ++i) {
      Vec3 vec = pullVert(mesh, f.ibo[i]);
      bbmin.x = std::min(bbmin.x, vec.x);
      bbmin.y = std::min(bbmin.y, vec.y);
      bbmin.z = std::min(bbmin.z, vec.z);

      bbmax.x = std::max(bbmax.x, vec.x);
      bbmax.y = std::max(bbmax.y, vec.y);
      bbmax.z = std::max(bbmax.z, vec.z);
      }

    f.centroid = (bbmin+bbmax)/2.f;
    f.bbmin    = bbmin;
    f.bbmax    = bbmax;
    }

  return frag;
  }

uint32_t PackedMesh::packBVH2(const zenkit::Mesh& mesh, std::vector<BVHNode>& nodes, Fragment* frag, size_t size) {
  auto pullVert = [&](uint32_t prim, uint32_t i, uint32_t& packedUv) {
    const uint32_t first   = prim * 3;
    const auto&    indices = mesh.polygons.vertex_indices;
    const uint32_t corner  = indices[first] == i ? first : (indices[first + 1] == i ? first + 1 : first + 2);
    const auto&    uv      = mesh.features[mesh.polygons.feature_indices[corner]].texture;
    packedUv               = packHalf2x16(uv);
    const auto& v          = mesh.vertices[i];
    return Tempest::Vec3(v.x, v.y, v.z);
  };

  assert(size > 0);
  if(size==1) {
    const auto& f = frag[0];
    BVHNode node = {};
    node.lmin     = pullVert(f.prim0, f.ibo[0], node.payload0);
    node.lmax     = pullVert(f.prim0, f.ibo[1], node.payload1);
    node.rmin     = pullVert(f.prim0, f.ibo[2], node.payload2);
    node.lmax -= node.lmin;
    node.rmin -= node.lmin;

    assert(nodes.size() <= ClasPacket::IndexMask);
    const uint32_t nId = uint32_t(nodes.size()) | (uint32_t(f.triangleFlags[0]) << 12) | (uint32_t(f.triangleFlags[1]) << 20);
    if(f.prim1 != 0xFFFFFFFF) {
      node.rmax = pullVert(f.prim1, f.ibo[3], node.payload3);
      node.rmax -= node.lmin;
      nodes.emplace_back(node);
      return uint32_t(nId | BVH_Tri2Node);
      }

    nodes.emplace_back(node);
    return uint32_t(nId | BVH_Tri1Node);
    }

  const auto   block = BvhPartition<Fragment>::split(frag, size);
  const size_t nId   = nodes.size();
  nodes.emplace_back();
  BVHNode node = {};
  node.payload0 = packBVH2(mesh, nodes, block[0].frag, block[0].size);
  node.payload1 = packBVH2(mesh, nodes, block[1].frag, block[1].size);
  node.lmin     = block[0].bbmin;
  node.lmax     = block[0].bbmax;
  node.rmin     = block[1].bbmin;
  node.rmax     = block[1].bbmax;
  nodes[nId]    = node;
  return uint32_t(nId | BVH_BoxNode);
  }

void PackedMesh::packMeshletsLnd(const zenkit::Mesh& mesh, bool buildClas) {
  auto& ibo  = mesh.polygons.vertex_indices;
  auto& feat = mesh.polygons.feature_indices;
  auto& mid  = mesh.polygons.material_indices;

  std::vector<uint32_t> mat(mesh.materials.size());
  for(size_t i=0; i<mesh.materials.size(); ++i)
    mat[i] = uint32_t(i);

  for(size_t i=0; i<mesh.materials.size(); ++i) {
    for(size_t r=i+1; r<mesh.materials.size(); ++r) {
      if(mat[i]==mat[r])
        continue;
      auto& a = mesh.materials[i];
      auto& b = mesh.materials[r];
      if(isVisuallySame(a,b))
        mat[r] = mat[i];
      }
    }

  std::vector<Prim> prim;
  prim.reserve(mid.size());
  for(size_t i=0; i<mid.size(); ++i) {
    Prim p;
    p.primId = uint32_t(i*3);
    p.mat    = mat[mid[i]];
    prim.push_back(p);
    }
  std::sort(prim.begin(), prim.end(), [](const Prim& a, const Prim& b){
    return std::tie(a.mat) < std::tie(b.mat);
    });

  PrimitiveHeap heap;
  heap.reserve(mid.size());
  std::vector<bool> used(mid.size(),false);

  vertices.reserve(mesh.vertices.size());
  indices .reserve(ibo.size());
  indices8.reserve(ibo.size());
  meshletBounds.reserve(prim.size()/MaxPrim);
  for(size_t i=0; i<prim.size();) {
    const auto mId   = prim[i].mat;
    const auto first = i;

    heap.clear();
    for(; i<prim.size() && prim[i].mat==mId; ++i) {
      const uint32_t id = prim[i].primId;

      auto a = mkUInt64(ibo[id+0],feat[id+0]);
      auto b = mkUInt64(ibo[id+1],feat[id+1]);
      auto c = mkUInt64(ibo[id+2],feat[id+2]);

      heap.push_back(std::make_pair(a, id));
      heap.push_back(std::make_pair(b, id));
      heap.push_back(std::make_pair(c, id));
      }

    if(heap.size()==0)
      continue;

    const size_t bvhOffset = bvhCLASRoot.size();
    if(buildClas) {
      auto frag = packQuads(mesh, prim.data() + first, i - first);
      if(!frag.empty())
        packCLAS(mesh, frag.data(), frag.size());
      }

    std::vector<Meshlet> meshlets = buildMeshlets(&mesh,nullptr,heap,used);
    for(size_t i=0; i<meshlets.size(); ++i)
      meshlets[i].updateBounds(mesh);

    SubMesh pack;
    pack.material  = mesh.materials[mId];
    pack.iboOffset = indices.size();
    for(auto& i:meshlets)
      i.flush(vertices,indices,indices8,meshletBounds,mesh);
    pack.iboLength = indices.size() - pack.iboOffset;
    pack.bvhOffset = bvhOffset;
    pack.bvhLength = bvhCLASRoot.size() - bvhOffset;
    if(pack.iboLength>0)
      subMeshes.push_back(std::move(pack));
    //dbgUtilization(meshlets);
    }
  }

void PackedMesh::packMeshletsObj(const zenkit::MultiResolutionMesh& mesh, PkgType type,
                                 const std::vector<SkeletalData>* skeletal) {
  auto* vId = (type==PK_VisualMorph) ? &verticesId : nullptr;

  size_t maxTri = 0;
  for(auto& sm:mesh.sub_meshes)
    maxTri = std::max(maxTri, sm.triangles.size());
  PrimitiveHeap heap;
  heap.reserve(maxTri);
  std::vector<bool> used(maxTri);

  for(size_t mId=0; mId<mesh.sub_meshes.size(); ++mId) {
    auto& sm      = mesh.sub_meshes[mId];
    auto& pack    = subMeshes[mId];
    pack.material = sm.mat;

    heap.clear();
    for(size_t i=0; i<sm.triangles.size(); ++i) {
      const uint16_t* ibo = sm.triangles[i].wedges;
      for(int x=0; x<3; ++x) {
        auto& wedge = sm.wedges[ibo[x]];
        auto vert = mkUInt64(wedge.index,ibo[x]);
        heap.push_back(std::make_pair(vert,uint32_t(i*3)));
        }
      }

    std::vector<Meshlet> meshlets = buildMeshlets(nullptr,&sm,heap,used);
    for(size_t i=0; i<meshlets.size(); ++i)
      meshlets[i].updateBounds(mesh);

    pack.iboOffset = indices.size();
    for(auto& i:meshlets)
      i.flush(vertices,verticesA,indices,indices8,vId,mesh.positions,sm.wedges,skeletal);
    pack.iboLength = indices.size() - pack.iboOffset;

    //dbgUtilization(meshlets);
    }
  }

std::vector<PackedMesh::Meshlet> PackedMesh::buildMeshlets(const zenkit::Mesh* mesh,
                                                           const zenkit::SubMesh* proto_mesh,
                                                           PrimitiveHeap& heap, std::vector<bool>& used) {
  heap.sort();
  std::fill(used.begin(), used.end(), false);

  const bool tightPacking = true;

  size_t  firstUnused = 0;
  size_t  firstVert   = 0;
  Meshlet active;

  std::vector<Meshlet> meshlets;
  while(true) {
    size_t triId = size_t(-1);

    for(size_t r=firstVert; r<active.vertSz; ++r) {
      auto i = active.vert[r];
      auto e = heap.equal_range(mkUInt64(i.first,i.second));
      for(auto it = e.first; it!=e.second; ++it) {
        auto id = it->second/3;
        if(used[id])
          continue;
        if(addTriangle(active,mesh,proto_mesh,id)) {
          used[id] = true;
          continue;
          }
        triId = id;
        break;
        }
      firstVert = r+1;
      }

    if(triId==size_t(-1) && active.indSz!=0 && !tightPacking) {
      // active.validate();
      meshlets.push_back(std::move(active));
      active.clear();
      firstVert = 0;
      continue;
      }

    if(triId==size_t(-1)) {
      for(auto i=heap.begin()+ptrdiff_t(firstUnused); i!=heap.end();) {
        if(used[i->second/3]) {
          ++i;
          continue;
          }
        firstUnused = size_t(std::distance(heap.begin(),i+1));
        triId       = i->second/3;
        break;
        }
      }

    if(triId!=size_t(-1) && addTriangle(active,mesh,proto_mesh,triId)) {
      used[triId] = true;
      continue;
      }

    if(active.indSz!=0) {
      // active.validate();
      meshlets.push_back(std::move(active));
      active.clear();
      firstVert = 0;
      }

    if(triId==size_t(-1))
      break;
    }

  return meshlets;
  }

bool PackedMesh::addTriangle(Meshlet& dest, const zenkit::Mesh* mesh, const zenkit::SubMesh* sm, size_t id) {
  if(mesh!=nullptr) {
    size_t id3  = id*3;
    auto&  ibo  = mesh->polygons.vertex_indices;
    auto&  feat = mesh->polygons.feature_indices;

    auto a = std::make_pair(ibo[id3+0],feat[id3+0]);
    auto b = std::make_pair(ibo[id3+1],feat[id3+1]);
    auto c = std::make_pair(ibo[id3+2],feat[id3+2]);
    return dest.insert(a,b,c);
    }

  const uint16_t* feat = sm->triangles[id].wedges;
  auto a = std::make_pair(sm->wedges[feat[0]].index, feat[0]);
  auto b = std::make_pair(sm->wedges[feat[1]].index, feat[1]);
  auto c = std::make_pair(sm->wedges[feat[2]].index, feat[2]);
  return dest.insert(a,b,c);
  }

void PackedMesh::debug(std::ostream &out) const {
  for(auto& i:vertices) {
    out << "v  " << i.pos[0]  << " " << i.pos[1]  << " " << i.pos[2]  << std::endl;
    out << "vn " << i.norm[0] << " " << i.norm[1] << " " << i.norm[2] << std::endl;
    out << "vt " << i.uv[0]   << " " << i.uv[1]  << std::endl;
    }

  for(auto& s:subMeshes) {
    out << "o " << s.material.name << std::endl;
    for(size_t i=0; i<s.iboLength; i+=3) {
      const uint32_t* tri = &indices[s.iboOffset+i];
      out << "f " << 1+tri[0] << " " << 1+tri[1] << " " << 1+tri[2] << std::endl;
      }
    }
  }

std::pair<Vec3, Vec3> PackedMesh::bbox() const {
  return std::make_pair(mBbox[0],mBbox[1]);
  }

void PackedMesh::computeBbox() {
  if(vertices.size()==0) {
    mBbox[0] = Vec3();
    mBbox[1] = Vec3();
    return;
    }

  mBbox[0].x = vertices[0].pos[0];
  mBbox[0].y = vertices[0].pos[1];
  mBbox[0].z = vertices[0].pos[2];
  mBbox[1] = mBbox[0];

  for(size_t i=1; i<vertices.size(); ++i) {
    mBbox[0].x = std::min(mBbox[0].x, vertices[i].pos[0]);
    mBbox[0].y = std::min(mBbox[0].y, vertices[i].pos[1]);
    mBbox[0].z = std::min(mBbox[0].z, vertices[i].pos[2]);

    mBbox[1].x = std::max(mBbox[1].x, vertices[i].pos[0]);
    mBbox[1].y = std::max(mBbox[1].y, vertices[i].pos[1]);
    mBbox[1].z = std::max(mBbox[1].z, vertices[i].pos[2]);
    }
  }

void PackedMesh::dbgUtilization(const std::vector<Meshlet>& meshlets) {
  size_t usedV = 0, allocatedV = 0;
  size_t usedP = 0, allocatedP = 0;
  for(auto i:meshlets) {
    usedV      += i.vertSz;
    allocatedV += MaxVert;

    usedP      += i.indSz;
    allocatedP += MaxInd;
    }

  float procentV = (float(usedV*100)/float(allocatedV));
  float procentP = (float(usedP*100)/float(allocatedP));
  procentV = float(procentV*100)/100.f;

  char buf[256] = {};
  std::snprintf(buf,sizeof(buf),"Meshlet usage: prim = %02.02f%%, vert = %02.02f%%, count = %d", procentP, procentV, int(meshlets.size()));
  Log::d(buf);
  if(procentV<25)
    Log::d("");
  if(usedV<usedP)
    Log::d("");
  }

void PackedMesh::dbgMeshlets(const zenkit::Mesh& mesh, const std::vector<Meshlet*>& meshlets) {
  std::ofstream out("dbg.obj");

  size_t off = 1;
  auto&  vbo = mesh.vertices;
  for(auto i:meshlets) {
    out << "o meshlet" << off <<" " << i->bounds.r << std::endl;
    for(size_t r=0; r<i->vertSz; ++r) {
      auto& v = vbo[i->vert[r].first];
      out << "v " << v.x << " " << v.y << " " << v.z << std::endl;
      }
    for(size_t r=0; r<i->indSz; r+=3) {
      auto tri = &i->indexes[r];
      out << "f " << off+tri[0] << " " << off+tri[1] << " " << off+tri[2] << std::endl;
      }
    off += i->vertSz;
    }
  }
