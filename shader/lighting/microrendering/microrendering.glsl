#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

#include "scene.glsl"

const uint  PointVoteThreads = 256u;
const uint  NULL             = 0;
const float probeGridStep    = 25;
const int   coreLod          = 0; // Trace down to 25 cm.
const int   lastCoreLod      = 8; // 64 m
const float coreRadius       = 1024.0 * 100.0;
const float SKY_DEPTH        = 0.999995;
const float probeRayDistance = 200*100; // Lumen rt-probe uses 200-meters range
const uint  BAD_BIT          = 0x8u;
const uint  Interpolated     = 0xFFFFFFFFu;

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
  int  pointCount;
  };

struct PointArrayHeader {
  uint count;
  uint selected;
  uint dbgLod;
  uint dbgLinks; // Two bits per corner, coarse cage first, then fine.
  };

struct point {
  uint  pNext;
  float weight;
  uint  payload;      // Zero when dormant, Interpolated or an atlas ID when active.
  uint  connectivity; // Coarse and fine visibility masks, then core LOD at bit 16.
  ivec3 pos;
  vec4 sh2R;
  vec4 sh2G;
  vec4 sh2B;
  };

vec4 probeSh2Basis(vec3 direction) {
  return vec4(0.282095, 0.488603 * direction.yzx);
  }

uint probeGridPosHash(ivec3 gridPos) {
  return (gridPos.x * 18397) + (gridPos.y * 20483) + (gridPos.z * 29303);
  }

uint packRequest(uint pixel, uint dirID, uint lod) {
  //FIXME: on large resolution engine will run out of bits
  // 4k+ in future will skip sime pixels completly - effectively make this shader half/quater res
  lod++; // non-zero bit pattern
  return (lod << 28) | (pixel << 3) | dirID;
  }

vec3 probeWorldPos(const SceneDesc scene, ivec2 frag, float depth, vec3 normal, out vec3 basePos) {
  const vec2 ndc  = ((frag.xy + 0.5) * scene.screenResInv) * 2.0 - vec2(1.0);
  const vec4 pos4 = scene.viewProjectLwcInv * vec4(ndc, depth, 1.0);

  // same as in direct lighting for now
  vec4  wpos4 = pos4 + vec4(normal * (0.0015 + 5.0*pos4.w), 0);
  vec3  wpos  = wpos4.xyz/wpos4.w;

  const float dist  = length(wpos);
  const float scale = coreRadius / max(dist, coreRadius);
  wpos *= scale;
  basePos = pos4.xyz / pos4.w * scale + scene.camPos;
  return wpos + scene.camPos;
  }

vec3 probeWorldPos(const SceneDesc scene, ivec2 frag, float depth, vec3 normal) {
  vec3 basePos;
  return probeWorldPos(scene, frag, depth, normal, basePos);
  }

int probeGridComputeLodOpt(float d) {
  const float firstTransition = 2.0 * 100.0;
  const float transitionBase  = 2.0;
  const float level           = log2(max(d / firstTransition, 0.01)) / log2(transitionBase);
  return clamp(1 + int(floor(level)), coreLod, lastCoreLod);
  }

int probeGridComputeLodSharc(vec3 pos, mat4 viewProject, float focalPx) {
  const float depth   = abs((viewProject * vec4(pos, 1.0)).w);
  const float stepMin = 8.0 * depth / focalPx;
  const float level   = log2(max(1.0, stepMin / probeGridStep));
  return clamp(int(ceil(level)), coreLod, lastCoreLod);
  }

int pointGridLod(const SceneDesc scene, vec3 pos) {
  return probeGridComputeLodSharc(pos, scene.viewProject, 0.5 * scene.screenRes.y * abs(scene.project[1][1]));
  }

int requestLod(uint vote) {
  return int(vote >> 28) - 1;
  }

uint requestPixel(uint vote) {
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
