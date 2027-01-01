#ifndef MICRORENDERING_SURFEL_QUERY_GLSL
#define MICRORENDERING_SURFEL_QUERY_GLSL

#include "microrendering.glsl"

uint firstSurfelLink(vec2 pixel) {
  const ivec2 tile = ivec2(pixel + SurfelTile / 2) / SurfelTile;
  return surfelBins[surfelBin(tile, scene.screenRes.x)];
  }

uint nextSurfel(inout uint link) {
  const uint id = link >> 2u;
  link = surfels[id].next[link & 3u];
  return id;
  }

float surfelWeight(vec2 pixel, vec3 pos, vec3 normal, uint id) {
  return surfelWeight(pixel, pos, normal, surfels[id].pixel, surfels[id].pos, surfels[id].normal, surfels[id].radius);
  }

#endif
