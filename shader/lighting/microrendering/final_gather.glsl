#ifndef MICRORENDERING_FINAL_GATHER_GLSL
#define MICRORENDERING_FINAL_GATHER_GLSL

uint findPoint(ivec3 gridPos) {
  const uint h = probeGridPosHash(gridPos) % uint(hashTable.length());
  uint id = hashTable[h];
  for(int i = 0; i < 8 && id != NULL && id <= pointHeader.count && id < points.length(); ++i) {
    if(points[id].pos == gridPos)
      return id;
    id = points[id].pNext;
    }
  return NULL;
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

vec3 finalGather(ivec2 pixel, vec3 normal) {
  const float z    = texelFetch(depth, pixel, 0).r;
  if(z >= SKY_DEPTH)
    return skyIrradiance(normal);
  if(pointHeader.count == 0u)
    return scene.ambient;

  vec3 basePos;
  const vec3 pos = probeWorldPos(scene, pixel, z, normal, basePos);
  const int  lod = pointGridLod(scene, pos);

  probeQuery cage;
  probeQueryInitialize(cage, pos, lod);

  mat3x4 sh = mat3x4(0.0);
  float weight = 0.0;
  while(probeQueryProceed(cage)) {
    const vec3 dir = probeQueryWorldPos(cage) - basePos;
    if(dot(dir, normal) <= 0.0)
      continue;

    const uint id = findPoint(probeQueryGridPos(cage));
    if(id == NULL)
      continue;

    const float w = max(0.01, dot(normalize(dir), normal)) / (dot(dir, dir) + 0.00001);
    sh += mat3x4(points[id].sh2R, points[id].sh2G, points[id].sh2B) * w;
    weight += w * points[id].weight;
    }
  if(weight <= 0.0)
    return scene.ambient;
  return vec3(irradianceL1(sh[0], normal), irradianceL1(sh[1], normal), irradianceL1(sh[2], normal)) / weight;
  }

#endif
