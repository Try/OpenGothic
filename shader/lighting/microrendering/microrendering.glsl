#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

const uint  NULL             = 0;
const float probeGridStep    = 25;
const int   coreLod          = 3; // 25 cm grid units, 2 m core spacing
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

vec3 probeWorldPos(ivec2 pixel, ivec2 size, float z, mat4 viewProjectInv) {
  const vec2 ndc = vec2(2 * pixel + 1) / vec2(size) - 1.0;
  const vec4 pos = viewProjectInv * vec4(ndc, z, 1.0);
  return pos.xyz / pos.w;
  }

float computeTargetCellSize(float d, float aperture, vec2 resolution, float pixelFeatureSize) {
  // Equation 2: Evaluate the angular factor based on resolution aspect ratio
  float term1 = aperture / resolution.x;
  float term2 = (aperture * resolution.x) / (resolution.y * resolution.y);
  float maxFactor = max(term1, term2);

  // Compute target feature size in world space
  float sw = d * tan(maxFactor * pixelFeatureSize);
  return sw;
  }

int probeGridComputeLod(float d, float projectionY, ivec2 size) {
  const float aperture = 2.0 * atan(1.0, abs(projectionY));
  const float target   = computeTargetCellSize(d, aperture, vec2(size), 8.0);
  return int(floor(log2(max(1.0, target / probeGridStep))));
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
