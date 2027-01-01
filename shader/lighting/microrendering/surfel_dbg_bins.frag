#version 450

#extension GL_GOOGLE_include_directive : enable

#include "microrendering.glsl"
#include "common.glsl"

layout(push_constant) uniform Push { int viewMode; };
layout(binding = 0, std140) uniform UboScene { SceneDesc scene; };
layout(binding = 2) uniform usampler2D gbufNormal;
layout(binding = 5, std430) readonly buffer b5 { uint surfelBins[]; };
layout(binding = 6, std430) readonly buffer b6 { SurfelArrayHeader surfelHeader; surfel surfels[]; };
layout(binding = 7) uniform sampler2D depth;

#include "surfel_query.glsl"

layout(location = 0) out vec4 outColor;

ivec2 survivors(ivec2 pixel) {
  const float z = texelFetch(depth, pixel, 0).r;
  if(z >= SKY_DEPTH)
    discard;
  const vec3 pos = surfacePosition(scene, pixel, z);
  const vec3 normal = normalFetch(gbufNormal, pixel);
  const vec2 p = pixel + 0.5;
  ivec2 counts = ivec2(0);
  uint link = firstSurfelLink(p);
  while(link != NULL) {
    const uint id = nextSurfel(link);
    if(surfelRadialWeight(p, surfels[id].pixel) <= 0.0)
      continue;
    ++counts.x;
    if(surfelWeight(p, pos, normal, id) > 0.0)
      ++counts.y;
    }
  return counts;
  }

vec4 heat(int count) {
  if(count == 0)
    return vec4(1, 0, 1, 1);
  if(count <= 3)
    return vec4(0, float(count - 1) * 0.5, float(3 - count) * 0.5, 1);
  const float t = clamp(log2(float(count) / 3.0), 0.0, 2.0);
  return vec4(min(t, 1.0), min(2.0 - t, 1.0), 0, 1);
  }

void main() {
  const ivec2 pixel = ivec2(gl_FragCoord.xy);
  if(viewMode >= 5) {
    const ivec2 counts = survivors(pixel);
    outColor = heat(viewMode == 5 ? counts.x : counts.y);
    return;
    }

  const ivec2 corner = pixel - (pixel + SurfelTile / 2) % SurfelTile;
  if(pixel.x == corner.x || pixel.y == corner.y) {
    outColor = vec4(0, 0, 0, 1);
    return;
    }
  const ivec2 center = (max(corner, ivec2(0)) + min(corner + SurfelTile, scene.screenRes)) / 2;
  ivec2 offset = pixel - center;
  const bool upper = offset.y < 0;
  if(viewMode == 4)
    offset.y += upper ? 3 : -3;
  if(abs(offset.y) > 2)
    discard;

  int count = 0;
  if(viewMode == 4) {
    const ivec2 counts = survivors(center);
    count = upper ? counts.x : counts.y;
    outColor = upper ? vec4(0, 1, 1, 1) : vec4(1, 1, 0, 1);
    } else {
    uint link = firstSurfelLink(gl_FragCoord.xy);
    while(link != NULL) {
      nextSurfel(link);
      ++count;
      }
    outColor = count <= 8 ? vec4(0, 1, 0, 1) : count <= 16 ? vec4(1, 1, 0, 1) : vec4(1, 0, 0, 1);
    }

  const int digits = count < 10 ? 1 : count < 100 ? 2 : count < 1000 ? 3 : 4;
  const ivec2 origin = ivec2(2 * digits + 1, -3);
  if(drawInt(vec2(offset - origin) * 2.0, count) == 0.0)
    discard;
  }
