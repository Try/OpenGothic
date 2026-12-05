#version 450
#extension GL_ARB_separate_shader_objects : enable

out gl_PerVertex {
  vec4 gl_Position;
  };
layout(location = 0) out vec2 UV;

#ifdef SKINNED
layout(location = 0) in vec3 inNormal;
layout(location = 1) in vec2 inUV;
layout(location = 2) in uint inColor;
layout(location = 3) in vec3 inPos0;
layout(location = 4) in vec3 inPos1;
layout(location = 5) in vec3 inPos2;
layout(location = 6) in vec3 inPos3;
layout(location = 7) in uint inBoneIds;
layout(location = 8) in vec4 inWeights;

layout(std430, binding = 1) readonly buffer Pose {
  mat4 bones[];
  };
#else
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in uint inColor;
#endif

layout(push_constant, std430) uniform UboPush {
  mat4 viewProject;
  };

void main() {
#ifdef SKINNED
  uvec4 ids = (uvec4(inBoneIds) >> uvec4(0, 8, 16, 24)) & 255u;
  vec3 inPos = (bones[ids.x] * vec4(inPos0, 1.0)).xyz * inWeights.x +
               (bones[ids.y] * vec4(inPos1, 1.0)).xyz * inWeights.y +
               (bones[ids.z] * vec4(inPos2, 1.0)).xyz * inWeights.z +
               (bones[ids.w] * vec4(inPos3, 1.0)).xyz * inWeights.w;
#endif
  UV          = inUV;
  gl_Position = viewProject*vec4(inPos,1.0);
  }
