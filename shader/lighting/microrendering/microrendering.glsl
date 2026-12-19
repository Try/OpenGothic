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

struct probe {
  uint  pNext;   // linked list
  uint  gbuffer; // G-buffer atlas tile index.
  ivec3 pos;

  vec4 sh2R;
  vec4 sh2G;
  vec4 sh2B;
  };

probe mkProbe(ivec3 pos, uint gptr) {
  probe ret;
  ret = probe(NULL, gptr, pos, vec4(0), vec4(0), vec4(0));
  return ret;
  }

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

vec3 _probeWorldPos(ivec2 pixel, ivec2 size, float z, mat4 viewProjectInv, vec3 camPos) {
  const vec2 ndc = vec2(2 * pixel + 1) / vec2(size) - 1.0;
  const vec4 pos = viewProjectInv * vec4(ndc, z, 1.0);
  const vec3 world = pos.xyz / pos.w;
  const vec3 delta = world - camPos;
  const float d = length(delta);
  return d > coreRadius ? camPos + delta * (coreRadius / d) : world;
  }

vec3 probeWorldPos(const SceneDesc scene, ivec2 frag, float depth, vec3 normal) {
  const vec2 ndc  = ((frag.xy + 0.5) * scene.screenResInv) * 2.0 - vec2(1.0);
  const vec4 pos4 = scene.viewProjectLwcInv * vec4(ndc, depth, 1.0);

  // same as in direct lighting for now
  vec4  wpos4 = pos4 + vec4(normal * (0.0015 + 5.0*pos4.w), 0);
  vec3  wpos  = wpos4.xyz/wpos4.w;

  const float dist  = length(wpos);
  if(dist > coreRadius)
    wpos *= (coreRadius/dist);
  return wpos + scene.camPos;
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

int probeGridComputeLod(vec3 pos, vec3 camPos, mat4 viewProject, float focalPx) {
  return probeGridComputeLodOpt(distance(pos, camPos));
  //return probeGridComputeLodSharc(pos, viewProject, focalPx);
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
  q.pHigh    = ivec3(ceil (gridPos));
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

#endif
