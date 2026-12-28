#ifndef MICRORENDERING_PROBE_INTERPOLATION_GLSL
#define MICRORENDERING_PROBE_INTERPOLATION_GLSL

#include "probe_lookup.glsl"

const float MinProbeFacing = 0.15;

bool facesProbe(vec3 delta, vec3 normal) {
  return dot(normal, -delta) > MinProbeFacing * length(delta);
  }

float visibility(uint id, vec3 pos, vec3 normal) {
  const vec3 delta = pos - vec3(probes[id].pos) * probeGridStep;
  if(!facesProbe(delta, normal))
    return 0.0;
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
  int    refineLod;
  };

#if defined(DBG_REPLAY)
uint discardedLinks(uint links) {
  // Collapse every nonzero two-bit code to blue.
  return (links | (links >> 1)) & 0x5555u;
  }
#endif

bool interpolateCage(vec3 surface, int lod, vec3 normal, bool fine, inout CageResult result) {
  const vec3 pos = receiverPosition(surface, normal, lod);
  probeQuery cage;
  probeQueryInitialize(cage, pos, lod);
  const vec3 f = fract(pos / cage.step);
  bool refine = false;
  bool complete = true;
  bool used = false;
#if defined(DBG_REPLAY)
  uint links = 0u;
#endif

  while(probeQueryProceed(cage)) {
    const float tri = probeCornerWeight(cage, f);
    if(tri <= 0.0)
      continue;
    const uint id = findProbe(probeQueryGridPos(cage));
    if(id == NULL) {
      complete = false;
      continue;
      }
    if((probes[id].bits & BAD_BIT) != 0u) {
#if defined(DBG_REPLAY)
      links |= 1u << (2 * (cage.iterator - 1));
#endif
      refine = true;
      continue;
      }
    const float w = tri * visibility(id, surface, normal);
#if defined(DBG_REPLAY)
    links |= (w > 0.0 ? 3u : 2u) << (2 * (cage.iterator - 1));
#endif
    if(w <= 0.0)
      continue;
    // Keep the coarse result until the first visible fine corner.
    if(fine && !used) {
      result.weight = 0.0;
      result.sh = mat3x4(0.0);
      }
    used = true;
    result.sh += mat3x4(probes[id].sh2R, probes[id].sh2G, probes[id].sh2B) * w;
    result.weight += w;
    }
#if defined(DBG_REPLAY)
  if(!fine)
    result.links = links;
  else if(used)
    result.links = discardedLinks(result.links) | (links << 16);
  else
    result.links |= discardedLinks(links) << 16;
#endif
  // Remember coarse coverage even when fine probes supply the final lighting.
  if(!fine && complete && result.weight < minCageWeight)
    result.refineLod = lod;
  return refine || result.weight < minCageWeight;
  }

CageResult interpolateProbes(vec3 pos, vec3 normal, int lod) {
  CageResult result = CageResult(0.0, mat3x4(0.0), 0u, coreLod);
  if(interpolateCage(pos, lod, normal, false, result) && lod > coreLod)
    interpolateCage(pos, lod - 1, normal, true, result);
  return result;
  }

#endif
