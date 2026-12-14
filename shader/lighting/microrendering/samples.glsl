#ifndef MICRORENDERING_SAMPLES_GLSL
#define MICRORENDERING_SAMPLES_GLSL

#include "common.glsl"

const uint TileSize       = 16u;
const uint SamplesPerTile = TileSize * TileSize;

vec3 sampleDirection(uvec2 pixel) {
  const uint  halfTile = TileSize / 2u;
  const bool  left     = pixel.x < halfTile;
  const uint  sector   = left ? halfTile - 1u - pixel.x : pixel.x - halfTile;
  const float angle    = ((float(sector) + 0.5) / float(halfTile) - 0.5) * M_PI;
  const float y        = 1.0 - (float(pixel.y) + 0.5) * (2.0 / float(TileSize));
  const float radial   = sqrt(1.0 - y * y);
  return vec3((left ? -1.0 : 1.0) * radial * cos(angle), y, radial * sin(angle));
  }

#endif
