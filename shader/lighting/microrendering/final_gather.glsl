#ifndef MICRORENDERING_FINAL_GATHER_GLSL
#define MICRORENDERING_FINAL_GATHER_GLSL

#include "lighting/microrendering/core_probe.glsl"
#include "lighting/microrendering/fine_probe.glsl"

layout(binding = 3, std430) readonly buffer CoreProbes { CoreProbe coreProbes[]; };
layout(binding = 5) uniform sampler2D depth;
layout(binding = 6, std430) readonly buffer FineProbes { FineProbe fineProbes[]; };
layout(binding = 7, std430) readonly buffer Votes { uint votes[]; };
layout(push_constant, std140) uniform Push {
  uvec3 coreGridSize;
  uint  fineGridSize;
  };

vec3 coreIrradiance(vec3 pos, vec3 n) {
  const ivec3 side = ivec3(greaterThanEqual(n, vec3(0)));
  const vec3  w   = n * n;
  const vec3  grid = clamp(pos / CoreSpacing - coreGridBase(scene.camPos, coreGridSize),
                           vec3(0), vec3(coreGridSize - 1u));
  const uvec3 low  = min(uvec3(grid), coreGridSize - 2u);
  const vec3  f    = grid - vec3(low);
  vec3 color = vec3(0);
  for(uint i = 0u; i < 8u; ++i) {
    const uvec3 offset = uvec3(probeCageOffset(i));
    const uint  id     = coreGridIndex(low + offset, coreGridSize);
    const vec3  tri    = mix(1.0 - f, f, vec3(offset));
    const vec3  light  = coreProbes[id].irradiance[0][side.x].rgb * w.x +
                         coreProbes[id].irradiance[1][side.y].rgb * w.y +
                         coreProbes[id].irradiance[2][side.z].rgb * w.z;
    color += light * (tri.x * tri.y * tri.z);
    }
  return color;
  }

vec3 finalGather(ivec2 pixel, vec3 normal) {
  const ivec2 size = textureSize(depth, 0);
  const float z    = texelFetch(depth, pixel, 0).r;
  const vec3  pos  = probeSurfacePosition(pixel, size, z, scene.viewProjectInv);
  const vec3  grid = pos / FineSpacing;
  const ivec3 low  = ivec3(floor(grid));
  const ivec3 base = fineGridBase(scene.camPos, fineGridSize);
  const vec3  f    = fract(grid);
  const vec3  core = coreIrradiance(pos, normal);
  if(any(lessThan(low, base - 1)) || any(greaterThanEqual(low, base + ivec3(fineGridSize))))
    return core;

  const uint  capacity = uint(fineProbes.length());

  float basis[9];
  for(uint i = 0u; i < 9u; ++i)
    basis[i] = probeShBasis(i, normal);

  vec3  color    = vec3(0);
  float weight   = 0.0;
  float coverage = 0.0;
  for(uint i = 0u; i < 8u; ++i) {
    const ivec3 offset = probeCageOffset(i);
    const ivec3 cell   = low + offset;
    const ivec3 local  = cell - base;
    if(any(lessThan(local, ivec3(0))) || any(greaterThanEqual(local, ivec3(fineGridSize))))
      continue;

    const uint slot = pcg3d(uvec3(cell)).x % capacity;
    const uint key  = fineGridKey(local, fineGridSize);
    // The vote identifies the cell whose SH is updated this frame. The slot may retain an older cell.
    if((votes[slot] & 0x7FFFFFFFu) != key || fineProbes[slot].valid == 0u ||
       any(notEqual(fineProbes[slot].cell, cell)))
      continue;

    const float normalBias = 2.5;
    const vec3  delta  = fineProbes[slot].pos - pos;
    const vec3  tri    = mix(1.0 - f, f, vec3(offset));
    const float front  = smoothstep(-2.0 * normalBias, normalBias, dot(delta, normal));
    const float cellW  = tri.x * tri.y * tri.z * front;
    if(cellW <= 0.0)
      continue;

    const float w = cellW / (1.0 + dot(delta, delta) / (FineSpacing * FineSpacing));
    vec3 irradiance = vec3(0);
    for(uint r = 0u; r < 9u; ++r)
      irradiance += fineProbes[slot].sh[r].rgb * basis[r];

    color    += max(irradiance, vec3(0)) * w;
    weight   += w;
    coverage += cellW;
    }
  return weight > 0.0 ? mix(core, color / weight, clamp(coverage, 0.0, 1.0)) : core;
  }

#endif
