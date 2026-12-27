#version 450

#include "common.glsl"

layout(push_constant, std430) uniform Push {
  vec2 origin;
  uint wordOffset;
  };

layout(binding = 0, std430) readonly buffer Numbers {
  int values[];
  };

layout(location = 0) out vec4 outColor;

void main() {
  if(drawInt(gl_FragCoord.xy - origin, values[wordOffset]) <= 0)
    discard;
  outColor = vec4(1);
  }
