#ifndef MICRORENDERING_PROBE_INTERPOLATION_GLSL
#define MICRORENDERING_PROBE_INTERPOLATION_GLSL

#include "probe_lookup.glsl"

const float MinProbeFacing = 0.15;

bool facesProbe(vec3 delta, vec3 normal) {
  return dot(normal, -delta) > MinProbeFacing * length(delta);
  }

float visibility(uint id, vec3 delta, vec3 normal) {
  const float d = length(delta);
  const float facing = dot(normal, -delta);
  const ivec2 texel = probeTilePixel(id, samplePixel(delta / d), uint(textureSize(probeDepth, 0).x));
  const float t = texelFetch(probeDepth, texel, 0).r * probeRayDistance;
  // Allow for the angular footprint of a single probe texel.
  return smoothstep(MinProbeFacing, 0.30, facing / d) * smoothstep(0.75 * d, d, t + 0.5);
  }

struct CageResult {
  float  weight;
  mat3x4 sh;
  uint   links;
  int    lod;
  bool   refine;
  bool   ambientFallback;
  };

#if defined(DBG_REPLAY)
uint discardedLinks(uint links) {
  // Collapse every nonzero two-bit code to blue.
  return (links | (links >> 1)) & 0x5555u;
  }
#endif

CageResult interpolateCage(vec3 surface, vec3 normal, int lod) {
  CageResult result = CageResult(0.0, mat3x4(0.0), 0u, lod, false, false);
  const vec3 pos = receiverPosition(surface, normal, lod);
  probeQuery cage;
  probeQueryInitialize(cage, pos, lod);
  const vec3 f = fract(pos / cage.step);
  bool complete = true;
  bool bad = false;
  bool occluded = false;

  while(probeQueryProceed(cage)) {
    const float tri = probeCornerWeight(cage, f);
    if(tri <= 0.0)
      continue;
    const ivec3 gridPos = probeQueryGridPos(cage);
    const uint id = findProbe(gridPos);
    if(id == NULL) {
      complete = false;
      continue;
      }
    const vec3 delta = surface - vec3(gridPos) * probeGridStep;
    const bool facing = facesProbe(delta, normal);
    if((probes[id].bits & BAD_BIT) != 0u) {
      bad = bad || facing;
#if defined(DBG_REPLAY)
      result.links |= 1u << (2 * (cage.iterator - 1));
#endif
      continue;
      }
    const float w = facing ? tri * visibility(id, delta, normal) : 0.0;
    occluded = occluded || (facing && w <= 0.0);
#if defined(DBG_REPLAY)
    result.links |= (w > 0.0 ? 3u : 2u) << (2 * (cage.iterator - 1));
#endif
    if(w <= 0.0)
      continue;
    result.sh += mat3x4(probes[id].sh2R, probes[id].sh2G, probes[id].sh2B) * w;
    result.weight += w;
    }
  result.ambientFallback = bad && !occluded;
  result.refine = complete && lod > coreLod && result.weight < minCageWeight;
  return result;
  }

CageResult interpolateProbes(vec3 pos, vec3 normal, int lod, int finest) {
  CageResult result = interpolateCage(pos, normal, lod);
  while(result.refine && result.lod > finest) {
    const CageResult fine = interpolateCage(pos, normal, result.lod - 1);
    const bool useFine = fine.weight > result.weight;
#if defined(DBG_REPLAY)
    // The link overlay has room for the last two cages.
    const uint prev = result.lod == lod ? result.links : result.links >> 16;
    result.links = useFine ? discardedLinks(prev) | (fine.links << 16)
                           : prev | (discardedLinks(fine.links) << 16);
#endif
    if(useFine) {
      result.weight = fine.weight;
      result.sh = fine.sh;
      }
    result.ambientFallback = fine.ambientFallback;
    result.lod = fine.lod;
    result.refine = fine.refine;
    }
  return result;
  }

#endif
