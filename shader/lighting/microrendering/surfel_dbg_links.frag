#version 450

layout(binding = 2) uniform sampler2D sceneDepth;

layout(location = 0) flat in vec3 color;
layout(location = 1) in float lineDistance;

layout(location = 0) out vec4 outColor;

void main() {
  const float depth = texelFetch(sceneDepth, ivec2(gl_FragCoord.xy), 0).r;
  if(gl_FragCoord.z > depth && mod(lineDistance, 12.0) >= 7.0)
    discard;
  outColor = vec4(color, 1);
  }
