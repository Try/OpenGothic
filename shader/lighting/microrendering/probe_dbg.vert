#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/microrendering.glsl"

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
layout(binding = 6, std430) readonly buffer Probes {
  uint numProbes;
  probe probes[];
  };

layout(location = 0) out vec3 proxy;
layout(location = 1) flat out vec4 sphere;
layout(location = 2) flat out uint surfaceIndex;

const uint index[36] = {
  0, 1, 3, 3, 1, 2,
  1, 5, 2, 2, 5, 6,
  5, 4, 6, 6, 4, 7,
  4, 0, 7, 7, 0, 3,
  3, 2, 7, 7, 2, 6,
  4, 5, 0, 0, 5, 1
  };

void main() {
  const uint id = uint(gl_InstanceIndex) + 1u;
  if(id > numProbes || id >= probes.length()) {
    gl_Position = vec4(0.0, 0.0, -1.0, 1.0);
    return;
    }

  const bool fine = probes[id].gbuffer == NULL;
  sphere      = vec4(vec3(probes[id].pos) * probeGridStep, (fine ? 0.1 : 0.7) * probeGridStep);
  proxy       = cubeCorner(index[gl_VertexIndex]);
  gl_Position = scene.viewProject * vec4(sphere.xyz + proxy * sphere.w, 1.0);
  surfaceIndex = fine ? NULL : id;
  }
