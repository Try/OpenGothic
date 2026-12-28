#ifndef MICRORENDERING_FINAL_GATHER_GLSL
#define MICRORENDERING_FINAL_GATHER_GLSL

uint findPoint(ivec3 gridPos) {
  // The point hash table has a power-of-two entry count.
  const uint h = probeGridPosHash(gridPos) & (uint(hashTable.length()) - 1u);
  uint id = hashTable[h];
  while(id != NULL && points[id].pos != gridPos)
    id = points[id].pNext;
  return id;
  }

// Geomerics nonlinear L1 reconstruction, evaluated per color channel.
// Precomputed Global Illumination in Frostbite (GDC 2018)
// Comparison: https://media.gdcvault.com/gdc2018/presentations/ODonnell_Yuriy_PrecomputedGI.pdf#page=55
// Shader: https://media.gdcvault.com/gdc2018/presentations/ODonnell_Yuriy_PrecomputedGI.pdf#page=61
float irradianceL1(vec4 sh, vec3 normal) {
  const float mean = 0.282095 * sh.x;
  const float len = length(sh.yzw);
  if(mean <= 0.0 || len == 0.0)
    return max(mean, 0.0);

  // The cosine-convolved linear term reaches twice the mean for a single light.
  const float k = min(0.5 * 0.488603 * len / mean, 1.0);
  const float q = clamp(0.5 + 0.5 * dot(sh.yzw, normal.yzx) / len, 0.0, 1.0);
  return mean * ((1.0 - k) / (1.0 + k) + 4.0 * k * pow(q, 1.0 + 2.0 * k));
  }

float gatherPoints(ivec2 pixel, float z, vec3 normal, out mat3x4 sh) {
  vec3 basePos;
  const vec3 pos = probeWorldPos(scene, pixel, z, normal, basePos);
  const int  lod = pointGridLod(scene, pos);

  const int stepSize = 1 << lod;
  const ivec3 low = ivec3(floor(pos / (probeGridStep * stepSize))) * stepSize;

  sh = mat3x4(0.0);
  float weight = 0.0;
  for(int i = 7; i >= 0; --i) {
    const ivec3 gridPos = low + ivec3(notEqual(ivec3(i) & ivec3(1, 2, 4), ivec3(0))) * stepSize;
    const vec3 dir = vec3(gridPos) * probeGridStep - basePos;
    const float facing = dot(dir, normal);
    if(facing <= 0.0)
      continue;

    const float d2 = dot(dir, dir);
    const float w  = max(0.01, facing * inversesqrt(d2)) / (d2 + 0.00001);
    const uint id = findPoint(gridPos);
    if(id == NULL || points[id].payload == 0u)
      continue;

    sh += mat3x4(points[id].sh2R, points[id].sh2G, points[id].sh2B) * w;
    weight += w * points[id].weight;
    }
  return weight;
  }

vec3 finalGather(ivec2 pixel, vec3 normal) {
  const float z = texelFetch(depth, pixel, 0).r;
  mat3x4 sh;
  float weight = 0.0;
  if(z < SKY_DEPTH && pointHeader.count != 0u)
    weight = gatherPoints(pixel, z, normal, sh);
  if(weight <= 0.0) {
    sh = mat3x4(probes[0].sh2R, probes[0].sh2G, probes[0].sh2B);
    weight = 1.0;
    }
  return vec3(irradianceL1(sh[0], normal), irradianceL1(sh[1], normal), irradianceL1(sh[2], normal)) / weight;
  }

#endif
