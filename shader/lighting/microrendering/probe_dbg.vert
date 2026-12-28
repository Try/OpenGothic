#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/microrendering.glsl"

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
layout(binding = 5, std430) readonly buffer Points { PointArrayHeader pointHeader; point points[]; };
layout(push_constant, std140) uniform Push { int viewMode; };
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
  const uint count = viewMode == 1 ? min(pointHeader.count, uint(points.length()) - 1u)
                                   : min(numProbes, uint(probes.length()) - 1u);
  if(id > count || (viewMode == 1 && points[id].payload == 0u)) {
    gl_Position = vec4(0.0, 0.0, -1.0, 1.0);
    return;
    }

  if(viewMode == 1) {
    const vec3 pos = vec3(points[id].pos) * probeGridStep;
    sphere = vec4(pos, 0.15 * probeGridStep * (1 << pointGridLod(scene, pos)));
    } else {
    sphere = vec4(vec3(probes[id].pos) * probeGridStep, 0.3 * probeGridStep);
    }
  proxy       = cubeCorner(index[gl_VertexIndex]);
  gl_Position = scene.viewProject * vec4(sphere.xyz + proxy * sphere.w, 1.0);
  surfaceIndex = id;
  }
