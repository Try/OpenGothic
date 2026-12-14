#ifndef MICRORENDERING_FINE_PROBE_GLSL
#define MICRORENDERING_FINE_PROBE_GLSL

const float FineSpacing = 100.0;
const uint  ProbeSamples = 128u;
const uint  ProbeMiss = 0xFFFFFFFFu;

// A band with N samples spans N/64 in |y|, giving every sample the same solid angle.
const uint  ProbeBandOffset[] = uint[](0u, 4u, 14u, 28u, 45u, ProbeSamples / 2u);
const float ProbeFullTurn = 6.283185307179586;

struct FineProbe {
  vec3  pos;
  float spacing;
  ivec3 cell;
  uint  valid;
  uint  diffuse;
  uint  normal;
  vec4  sh[9];
  };

struct ProbeWork {
  uvec4 draw;
  uvec4 raster;
  uvec4 convolve;
  uvec4 fineRaster;
  };

ivec3 fineGridBase(vec3 cameraPos, uint gridSize) {
  return ivec3(floor(cameraPos / FineSpacing)) - ivec3(gridSize / 2u);
  }

ivec3 fineGridCell(uint key, uint gridSize) {
  return ivec3(key % gridSize, (key / gridSize) % gridSize, key / (gridSize * gridSize));
  }

uint fineGridKey(ivec3 cell, uint gridSize) {
  return uint(cell.x) + gridSize * (uint(cell.y) + gridSize * uint(cell.z));
  }

ivec3 probeCageOffset(uint corner) {
  return ivec3(corner & 1u, (corner >> 1u) & 1u, corner >> 2u);
  }

vec3 probeSurfacePosition(ivec2 pixel, ivec2 size, float depth, mat4 viewProjectInv) {
  const vec2 ndc  = (vec2(pixel) + 0.5) * (2.0 / vec2(size)) - 1.0;
  const vec4 wpos = viewProjectInv * vec4(ndc, depth, 1.0);
  return wpos.xyz / wpos.w;
  }

uint probeSampleBand(uint polarIndex) {
  uint band = 0u;
  for(uint i = 1u; i < ProbeBandOffset.length() - 1u; ++i)
    band += uint(polarIndex >= ProbeBandOffset[i]);
  return band;
  }

uint probeSampleIndex(vec3 dir) {
  const uint  hemisphere = ProbeSamples / 2u;
  const float y          = abs(dir.y) * inversesqrt(dot(dir, dir));
  const uint  polarIndex = uint(clamp((1.0 - y) * float(hemisphere), 0.0, float(hemisphere - 1u)));
  const uint  band       = probeSampleBand(polarIndex);
  const uint  start      = ProbeBandOffset[band];
  const uint  count      = ProbeBandOffset[band + 1u] - start;
  const float angle      = dir.x != 0.0 ? atan(dir.z, dir.x) / ProbeFullTurn : 0.25 * sign(dir.z);
  const float offset     = float(band & 1u) * 0.5;
  const uint  sector     = min(uint(fract(angle - offset / float(count)) * float(count)), count - 1u);
  return start + sector + (dir.y < 0.0 ? hemisphere : 0u);
  }

vec3 probeSampleVector(uint sampleId) {
  const uint  hemisphere = ProbeSamples / 2u;
  const uint  index      = sampleId % hemisphere;
  const uint  band       = probeSampleBand(index);
  const uint  start      = ProbeBandOffset[band];
  const uint  count      = ProbeBandOffset[band + 1u] - start;
  const float y          = 1.0 - (float(start) + 0.5 * float(count)) / float(hemisphere);
  const float offset     = float(band & 1u) * 0.5;
  const float angle      = (float(index - start) + 0.5 + offset) * (ProbeFullTurn / float(count));
  const float radial     = sqrt(1.0 - y * y);
  return vec3(radial * cos(angle), sampleId < hemisphere ? y : -y, radial * sin(angle));
  }

ivec2 probeSamplePixel(uint id, uint sampleId, uint width) {
  const uint index = id * ProbeSamples + sampleId;
  return ivec2(index % width, index / width);
  }

float probeShBasis(uint i, vec3 n) {
  const float value[9] = {0.282095,
                          0.488603 * n.y, 0.488603 * n.z, 0.488603 * n.x,
                          1.092548 * n.x * n.y, 1.092548 * n.y * n.z, 0.315392 * (3.0 * n.z * n.z - 1.0),
                          1.092548 * n.x * n.z, 0.546274 * (n.x * n.x - n.y * n.y)};
  return value[i];
  }

#endif
