#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/core_probe.glsl"
#include "lighting/microrendering/fine_probe.glsl"

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
#if defined(FINE)
layout(binding = 1, std430) readonly buffer Probes {
  FineProbe probes[];
  };
layout(binding = 2, std430) readonly buffer Visible { uint visible[]; };
#else
layout(binding = 1, std430) readonly buffer Probes {
  CoreProbe probes[];
  };
#endif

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
#if defined(FINE)
  const uint id = visible[gl_InstanceIndex];
#else
  const uint id = gl_InstanceIndex;
#endif
  const float spacing = probes[id].spacing;
  if(spacing == 0.0) {
    gl_Position = vec4(0.0, 0.0, -1.0, 1.0);
    return;
    }

  sphere      = vec4(probes[id].pos, 0.12 * spacing);
  proxy       = cubeCorner(index[gl_VertexIndex]);
  gl_Position = scene.viewProject * vec4(sphere.xyz + proxy * sphere.w, 1.0);
#if defined(FINE)
  surfaceIndex = probes[id].diffuse;
#else
  surfaceIndex = id;
#endif
  }
