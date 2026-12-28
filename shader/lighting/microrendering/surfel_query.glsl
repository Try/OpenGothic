#ifndef MICRORENDERING_SURFEL_QUERY_GLSL
#define MICRORENDERING_SURFEL_QUERY_GLSL

#include "microrendering.glsl"

uint firstSurfelLink(vec2 pixel) {
  const ivec2 tile = ivec2(pixel) / SurfelBinSize;
  return surfelBins[surfelBin(tile, surfelBinCount(scene.screenRes).x)];
  }

uint nextSurfel(inout uint link) {
  const uint id = link >> 4u;
  link = surfels[id].next[link & 15u];
  return id;
  }

float surfelWeight(vec2 pixel, vec3 pos, vec3 normal, vec2 center, vec3 origin, vec3 n, float radius) {
  const vec2 offset = (pixel - center) / SurfelRadius;
  const float radial = 1.0 - dot(offset, offset);
  const float alignment = dot(normal, n);
  if(radial <= 0.0 || alignment <= 0.6)
    return 0.0;
  const vec3 delta = (pos - origin) / max(radius, 0.001);
  const float plane = max(abs(dot(n, delta)), abs(dot(normal, delta)));
  return radial * smoothstep(0.6, 1.0, alignment) * (1.0 - smoothstep(0.08, 0.3, plane))
         * (1.0 - smoothstep(4.0, 16.0, dot(delta, delta)));
  }

float surfelWeight(vec2 pixel, vec3 pos, vec3 normal, uint id) {
  return surfelWeight(pixel, pos, normal, surfels[id].pixel, surfels[id].pos, surfels[id].normal, surfels[id].radius);
  }

#endif
