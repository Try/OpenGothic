#version 450
#extension GL_ARB_separate_shader_objects : enable

#ifdef PT_NRD
  #include "scene.glsl"
  #include "lighting/pt/pt_signal.glsl"
  layout(binding = 2) uniform sampler2D surface;
  layout(binding = 1, std140) readonly buffer UboScene {
    SceneDesc scene;
    };
#endif

layout(binding = 0) uniform sampler2D src;

layout(location = 0) out vec4 outColor;

void main() {
  vec4 pixel = texelFetch(src, ivec2(gl_FragCoord.xy), 0);
  #ifdef PT_NRD
    vec4 material = texelFetch(surface, ivec2(gl_FragCoord.xy), 0);
   
    outColor = vec4(pixel.rgb * ptDiffuseFactor(material) * //restore albedo
    (scene.exposure / PtRadianceScale), 1.0); //To restore the original values scale, divide by PtRadianceScale
  #else
    outColor = pixel;
  #endif
  }
