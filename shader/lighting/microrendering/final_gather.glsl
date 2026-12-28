#ifndef MICRORENDERING_FINAL_GATHER_GLSL
#define MICRORENDERING_FINAL_GATHER_GLSL

#include "surfel_query.glsl"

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

float gatherSurfels(vec2 pixel, vec3 pos, vec3 normal, out mat3x4 sh) {
  sh = mat3x4(0.0);
  float weight = 0.0;
  uint link = firstSurfelLink(pixel);
  while(link != NULL) {
    const uint id = nextSurfel(link);
    const float w = surfelWeight(pixel, pos, normal, id);
    if(w <= 0.0)
      continue;
    sh += mat3x4(surfels[id].sh2R, surfels[id].sh2G, surfels[id].sh2B) * w;
    weight += w * surfels[id].weight;
    }
  return weight;
  }

vec3 evaluateSH(mat3x4 sh, vec3 normal, float weight) {
  return vec3(irradianceL1(sh[0], normal), irradianceL1(sh[1], normal), irradianceL1(sh[2], normal)) / weight;
  }

vec3 finalGather(ivec2 pixel, vec3 normal) {
  const float z = texelFetch(depth, pixel, 0).r;
  mat3x4 sh;
  float weight;
  vec3 pos;
  if(z >= SKY_DEPTH) {
    sh = mat3x4(probes[0].sh2R, probes[0].sh2G, probes[0].sh2B);
    weight = 1.0;
    } else {
    pos = surfacePosition(scene, pixel, z);
    weight = gatherSurfels(pixel + 0.5, pos, normal, sh);
    }
  if(weight > 0.0)
    return evaluateSH(sh, normal, weight);

  // Keep the best color across fallback levels to avoid keeping two sets of SH coefficients live.
  vec3 color = vec3(0.0);
  float best = 0.0;
  const int lod = probeGridComputeLodOpt(distance(pos, scene.camPos));
  for(int level = lod; ; --level) {
    const CageResult cage = interpolateCage(pos, normal, level);
    if(cage.weight > best) {
      best = cage.weight;
      color = evaluateSH(cage.sh, normal, best);
      }
    if(!cage.refine) {
      if(best > 0.0)
        return color;
      return cage.ambientFallback ? scene.ambient : vec3(0.0);
      }
    }
  }

#endif
