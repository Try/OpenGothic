#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

#include "scene.glsl"

const uint  NULL             = 0;
const float probeGridStep    = 25;
const int   coreLod          = 0; // Trace down to 25 cm.
const int   lastCoreLod      = 8; // 64 m
const float coreRadius       = 1024.0 * 100.0;
const float SKY_DEPTH        = 0.999995;
const float probeRayDistance = 200*100; // Lumen rt-probe uses 200-meters range
const float minCageWeight    = 0.05;
const uint  BAD_BIT          = 0x8u;
const int   SurfelTile       = 16;
const float SurfelRadius     = 0.5 * SurfelTile;

struct probe {
  uint  pNext;   // linked list
  ivec3 pos;
  uint  bits;

  vec4 sh2R;
  vec4 sh2G;
  vec4 sh2B;
  };

struct FreeListHeader {
  uint probeCount;
  };

// One 128-byte record per tile. All candidates fit in a single 32-bit region mask.
const uint SplatCapacity = 31u;

struct SplatTile {
  uint count;
  uint ids[SplatCapacity];
  };

struct SurfelArrayHeader {
  uint count;
  uint selected;
  uint dbgLod; // Coarse level of the last pair visited.
  uint dbgLinks; // Two bits per corner, coarse cage first, then fine.
  };

struct SurfelHistory {
  vec3 pos;
  uint alive;
  vec3 normal;
  int  refineLod;
  };

const uint SurfelFresh  = 1u;
const uint SurfelRefine = 2u;

struct surfel {
  vec3  pos;
  float weight;
  vec3  normal;
  int   refineLod;
  vec4  sh2R;
  vec4  sh2G;
  vec4  sh2B;
  vec2  pixel;
  float radius;
  uint  flags;
  uvec4 next; // Links pack the surfel ID and the two-bit corner index.
  };

vec4 probeSh2Basis(vec3 direction) {
  return vec4(0.282095, 0.488603 * direction.yzx);
  }

uint probeGridPosHash(ivec3 gridPos) {
  return (gridPos.x * 18397) + (gridPos.y * 20483) + (gridPos.z * 29303);
  }

vec3 surfacePosition(const SceneDesc scene, ivec2 frag, float depth) {
  const vec2 ndc = (frag + 0.5) * scene.screenResInv * 2.0 - 1.0;
  const vec4 pos = scene.viewProjectLwcInv * vec4(ndc, depth, 1.0);
  const vec3 rel = pos.xyz / pos.w;
  return scene.camPos + rel * (coreRadius / max(length(rel), coreRadius));
  }

// A bin is centered on each tile vertex, including the border past the last tile.
uint surfelBin(ivec2 tile, int width) {
  const int pitch = (width + SurfelTile - 1) / SurfelTile + 1;
  return uint(tile.y * pitch + tile.x);
  }

ivec2 surfelBinCorner(vec2 pixel, int i) {
  return ivec2(pixel) / SurfelTile + ivec2(i & 1, i >> 1);
  }

float surfelRadialWeight(vec2 pixel, vec2 center) {
  const vec2 offset = (pixel - center) / SurfelRadius;
  return 1.0 - dot(offset, offset);
  }

float surfelWeight(vec2 pixel, vec3 pos, vec3 normal, vec2 center, vec3 origin, vec3 n, float radius) {
  const float radial = surfelRadialWeight(pixel, center);
  const float alignment = dot(normal, n);
  if(radial <= 0.0 || alignment <= 0.6)
    return 0.0;
  const vec3 delta = (pos - origin) / max(radius, 0.001);
  const float plane = max(abs(dot(n, delta)), abs(dot(normal, delta)));
  return radial * smoothstep(0.6, 1.0, alignment) * (1.0 - smoothstep(0.08, 0.3, plane))
         * (1.0 - smoothstep(4.0, 16.0, dot(delta, delta)));
  }

float surfelRadius(const SceneDesc scene, vec3 pos) {
  const float depth = abs((scene.viewProject * vec4(pos, 1.0)).w);
  return SurfelRadius * depth / (0.5 * scene.screenRes.y * abs(scene.project[1][1]));
  }

int probeGridComputeLodOpt(float d) {
  const float firstTransition = 2.0 * 100.0;
  const float transitionBase  = 2.0;
  const float level           = log2(max(d / firstTransition, 0.01)) / log2(transitionBase);
  return clamp(1 + int(floor(level)), coreLod, lastCoreLod);
  }

vec3 receiverPosition(vec3 pos, vec3 normal, int lod) {
  // A surface on a grid plane needs nonzero weights on its front side.
  return pos + normal * (0.1 * probeGridStep * (1 << lod));
  }

// A vote packs 4 bits of LOD, 25 bits of surfel ID and 3 bits of cage corner.
// Offset the LOD so an empty slot always loses the atomicMax vote.
uint packRequest(uint surfelId, uint corner, int lod) {
  return (uint(lod + 1) << 28) | (surfelId << 3) | corner;
  }

int requestCorner(uint vote) {
  return int(vote & 7u);
  }

int requestLod(uint vote) {
  return int(vote >> 28) - 1;
  }

uint requestSurfel(uint vote) {
  return (vote >> 3) & 0x1FFFFFFu;
  }

struct probeQuery {
  int   lod;
  float step;
  ivec3 pLow, pHigh;

  int   iterator;
  ivec3 px;
  };

void probeQueryInitialize(out probeQuery q, vec3 pos, int lod) {
  const float step    = probeGridStep*(1 << lod);
  const vec3  gridPos = pos/step;

  q.pLow     = ivec3(floor(gridPos));
  q.pHigh    = q.pLow + ivec3(1);
  q.iterator = 0;
  q.step     = step;
  q.lod      = lod;
  }

bool probeQueryProceed(inout probeQuery q) {
  bool x = (q.iterator & 0x1)!=0;
  bool y = (q.iterator & 0x2)!=0;
  bool z = (q.iterator & 0x4)!=0;

  ivec3 px = ivec3(x ? q.pLow.x : q.pHigh.x,
                   y ? q.pLow.y : q.pHigh.y,
                   z ? q.pLow.z : q.pHigh.z);

  q.px      = px;
  q.iterator++;
  return q.iterator<=8;
  }

bool probeQueryProceed(inout probeQuery q, int id) {
  q.iterator = id;
  return probeQueryProceed(q);
  }

vec3 probeQueryWorldPos(in probeQuery q) {
  return q.px*q.step;
  }

ivec3 probeQueryGridPos(in probeQuery q) {
  return q.px*(1 << q.lod);
  }

float probeCornerWeight(in probeQuery q, vec3 f) {
  const ivec3 corner = ivec3(q.iterator - 1);
  const vec3 tri = mix(f, 1.0 - f, notEqual(corner & ivec3(1, 2, 4), ivec3(0)));
  return tri.x * tri.y * tri.z;
  }

#endif
