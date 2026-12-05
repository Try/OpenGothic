#version 460

#extension GL_EXT_samplerless_texture_functions : enable

layout(location = 0) in flat vec2 originPx;
layout(location = 0) out vec4 outColor;

layout(binding = 1) uniform texture2D depth;

void main() {
  const float along = length(gl_FragCoord.xy - originPx);
  if(mod(along, 12.0) >= 7.0)
    discard;

  const float sceneDepth = texelFetch(depth, ivec2(gl_FragCoord.xy), 0).x;
  const float gray       = gl_FragCoord.z < sceneDepth ? 0.2 : 0.0;
  outColor = vec4(vec3(gray), 1.0);
  }
