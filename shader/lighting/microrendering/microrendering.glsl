#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

const uint  NULL             = 0;
const float probeGridStep    = 25;
const int   coreLod          = 3;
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

struct ProbeBounds {
  ivec3 minPos;
  uint  allocationCount;
  ivec4 maxPos;
  };

vec4 probeSh2Basis(vec3 direction) {
  return vec4(0.282095, 0.488603 * direction.yzx);
  }

uint probeGridPosHash(ivec3 gridPos) {
  return (gridPos.x * 18397) + (gridPos.y * 20483) + (gridPos.z * 29303);
  }

int probeGridComputeLod(ivec2 fragCoord, ivec2 screenSize, float z, mat4 viewProjectInv, float bias) {
  const vec2  inPosL = vec2(2*(fragCoord+ivec2(-1,0))+ivec2(1,1))/vec2(screenSize) - vec2(1,1);
  const vec2  inPosR = vec2(2*(fragCoord+ivec2(+1,0))+ivec2(1,1))/vec2(screenSize) - vec2(1,1);

  const vec4  posL   = viewProjectInv*vec4(inPosL.xy,z,1);
  const vec4  posR   = viewProjectInv*vec4(inPosR.xy,z,1);

  const float dp     = distance(posL.xyz/posL.w, posR.xyz/posR.w)/probeGridStep;

  const int ilog     = max(0, int(bias + log2(dp)));
  return int(ilog);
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
