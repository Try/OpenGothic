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

  const vec4 basis = probeSh2Basis(normal);
  vec3  light  = vec3(0);
  float weight = 0.0;
  while(probeQueryProceed(cage)) {
    const vec3 dir = probeQueryWorldPos(cage) - basePos;
    if(dot(dir, normal) <= 0.0)
      continue;

    const uint id = findPoint(probeQueryGridPos(cage));
    if(id == NULL)
      continue;

    const float w = max(0.01, dot(normalize(dir), normal)) / (dot(dir, dir) + 0.00001);
    light += vec3(dot(points[id].sh2R, basis), dot(points[id].sh2G, basis), dot(points[id].sh2B, basis)) * w;
    weight += w * points[id].weight;
    }
  // return weight > 0.0 ? max(light, vec3(0)) / weight : vec3(1000,0,0);
  return weight > 0.0 ? max(light, vec3(0)) / weight : scene.ambient;
  }

#endif
