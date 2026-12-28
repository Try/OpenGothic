#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/microrendering.glsl"

const float PointRadius = 2.0;
const vec2 quad[6] = {
  vec2(-1, -1), vec2(1, -1), vec2(1, 1),
  vec2(-1, -1), vec2(1, 1), vec2(-1, 1)
  };

const uint index[36] = {
  0, 1, 3, 3, 1, 2,
  1, 5, 2, 2, 5, 6,
  5, 4, 6, 6, 4, 7,
  4, 0, 7, 7, 0, 3,
  3, 2, 7, 7, 2, 6,
  4, 5, 0, 0, 5, 1
  };

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
layout(binding = 5, std430) readonly buffer b5 { SurfelArrayHeader surfelHeader; surfel surfels[]; };
layout(push_constant, std140) uniform Push { int viewMode; };
layout(binding = 6, std430) readonly buffer b6 {
  uint numProbes;
  probe probes[];
  };

layout(location = 0) out vec3 proxy;
layout(location = 1) flat out vec4 sphere;
layout(location = 2) flat out uint surfaceIndex;

void main() {
  const uint id = uint(gl_InstanceIndex) + 1u;
  const uint count = viewMode == 1 ? min(surfelHeader.count, uint(surfels.length()) - 1u)
                                   : min(numProbes, uint(probes.length()) - 1u);
  if(id > count) {
    gl_Position = vec4(0.0, 0.0, -1.0, 1.0);
    return;
    }

  surfaceIndex = id;
  if(viewMode == 1) {
    const vec3 pos = surfels[id].pos;
    const vec4 clip = scene.viewProject * vec4(pos, 1.0);
    const vec4 front = scene.viewProject * vec4(pos + surfels[id].normal * 0.5, 1.0);
    proxy = vec3(quad[gl_VertexIndex], 0.0);
    gl_Position = clip;
    gl_Position.xy += proxy.xy * (2.0 * PointRadius) * scene.screenResInv * clip.w;
    if(front.w > 0.0)
      gl_Position.z = min(clip.z, front.z * clip.w / front.w);
    return;
    }

  sphere      = vec4(vec3(probes[id].pos) * probeGridStep, 0.3 * probeGridStep);
  proxy       = cubeCorner(index[gl_VertexIndex]);
  gl_Position = scene.viewProject * vec4(sphere.xyz + proxy * sphere.w, 1.0);
  }
