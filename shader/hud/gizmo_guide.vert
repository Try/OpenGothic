#version 450

#include "scene.glsl"

layout(location = 0) out flat vec2 originPx;

layout(std140, push_constant) uniform Push {
  vec3 origin;
  uint axes;
  };

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };

void main() {
  const uint mask = gl_InstanceIndex == 0 ? axes : axes & (axes - 1);
  const int  axis = findLSB(mask);
  const vec4 clipOrigin = scene.viewProject * vec4(origin, 1.0);
  if(clipOrigin.w <= 0) {
    originPx = vec2(0);
    gl_Position = vec4(2, 2, 2, 1);
    return;
    }

  vec3 pos = origin;
  pos[axis] -= float(gl_VertexIndex) * 100.0;

  originPx = (clipOrigin.xy / clipOrigin.w * 0.5 + 0.5) / scene.screenResInv;
  gl_Position = scene.viewProject * vec4(pos, 1.0);
  }
