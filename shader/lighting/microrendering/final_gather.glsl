#ifndef MICRORENDERING_FINAL_GATHER_GLSL
#define MICRORENDERING_FINAL_GATHER_GLSL

#include "lighting/microrendering/microrendering.glsl"

layout(binding = 5, std430) readonly buffer HashTable { uint hashTable[]; };
layout(binding = 6, std430) readonly buffer Probes { uint numProbes; probe probes[]; };
layout(binding = 7) uniform sampler2D depth;

uint findProbe(ivec3 gridPos) {
  const uint h = probeGridPosHash(gridPos) % uint(hashTable.length());
  uint id = hashTable[h];
  for(int i = 0; i < 8 && id != NULL && id <= numProbes && id < probes.length(); ++i) {
    if(probes[id].pos == gridPos)
      return id;
    id = probes[id].pNext;
    }
  return NULL;
  }

vec3 finalGather(ivec2 pixel, vec3 normal) {
  const ivec2 size = textureSize(depth, 0);
  const float z    = texelFetch(depth, pixel, 0).r;
  if(numProbes == 0u || z >= SKY_DEPTH)
    return skyIrradiance(normal);

  const vec2 ndc  = (vec2(pixel) + 0.5) * (2.0 / vec2(size)) - 1.0;
  const vec4 wpos = scene.viewProjectInv * vec4(ndc, z, 1.0);
  const vec3 pos  = wpos.xyz / wpos.w;
  const int  lod  = max(probeGridComputeLod(pixel, size, z, scene.viewProjectInv, scene.probeGridBias), coreLod);

  probeQuery cage;
  probeQueryInitialize(cage, pos, lod);

  const vec3 f = fract(pos / cage.step);
  // The probe stores radiance SH. Apply the normalized Lambert kernel for diffuse shading.
  const vec4 basis = probeSh2Basis(normal) * vec4(1.0, vec3(2.0 / 3.0));
  vec3  light  = vec3(0);
  float weight = 0.0;
  while(probeQueryProceed(cage)) {
    const ivec3 corner = ivec3(cage.iterator - 1);
    const vec3  tri    = mix(f, 1.0 - f, notEqual(corner & ivec3(1, 2, 4), ivec3(0)));
    const float w      = tri.x * tri.y * tri.z;
    if(w <= 0.0 || dot(probeQueryWorldPos(cage) - pos, normal) < -0.1)
      continue;

    const uint id = findProbe(probeQueryGridPos(cage));
    if(id == NULL)
      continue;

    light += vec3(dot(probes[id].sh2R, basis), dot(probes[id].sh2G, basis), dot(probes[id].sh2B, basis)) * w;
    weight += w;
    }
  return weight > 0.0 ? max(light / weight, vec3(0)) : skyIrradiance(normal);
  }

#endif
