#ifndef MICRORENDERING_SAMPLES_GLSL
#define MICRORENDERING_SAMPLES_GLSL

#include "common.glsl"
#include "microrendering.glsl"

const uint TileSize       = 16u;
const uint SamplesPerTile = TileSize * TileSize;
const uint ProbeMiss      = 0xFFFFFFFFu;

uint packProbeHit(uint meshlet, uint prim, float distance) {
  // Keep depth in the high bits for atomicMin and reserve code 1023 for misses.
  const uint depth = uint(clamp(distance / probeRayDistance, 0.0, 1.0) * 1022.0 + 0.5);
  return (depth << 22u) | (prim << 16u) | meshlet;
  }

bool needsFineRaster(float distance2, float radius, float rayDistance) {
  const float mul        = 1;
  const float fineRadius = mul * 2.0 / float(TileSize);
  const float reach      = rayDistance + radius;
  const float near       = 100 + radius;

  if(distance2 > near * near)
    return false; // only close by

  if(distance2 > reach * reach)
    return false;

  return radius * radius >= distance2 * fineRadius * fineRadius;
  }

ivec2 probeTilePixel(uint tile, uvec2 pixel, uint width) {
  const uint tilesPerRow = width / TileSize;
  return ivec2(uvec2(tile % tilesPerRow, tile / tilesPerRow) * TileSize + pixel);
  }

vec3 sampleDirection(uvec2 pixel) {
  const uint  halfTile = TileSize / 2u;
  const bool  left     = pixel.x < halfTile;
  const uint  sector   = left ? halfTile - 1u - pixel.x : pixel.x - halfTile;
  const float angle    = ((float(sector) + 0.5) / float(halfTile) - 0.5) * M_PI;
  const float y        = 1.0 - (float(pixel.y) + 0.5) * (2.0 / float(TileSize));
  const float radial   = sqrt(1.0 - y * y);
  return vec3((left ? -1.0 : 1.0) * radial * cos(angle), y, radial * sin(angle));
  }

uvec2 samplePixel(vec3 direction) {
  const uint  halfTile = TileSize / 2u;
  const float angle    = direction.x != 0.0 ? atan(direction.z, abs(direction.x)) : 0.5 * M_PI * sign(direction.z);
  const uint  sector   = uint(clamp((angle / M_PI + 0.5) * float(halfTile), 0.0, float(halfTile - 1u)));
  const uint  x        = direction.x < 0.0 ? halfTile - 1u - sector : halfTile + sector;
  const uint  y        = uint(clamp((1.0 - direction.y) * float(halfTile), 0.0, float(TileSize - 1u)));
  return uvec2(x, y);
  }

#endif
