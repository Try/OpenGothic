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
    vec4  material = texelFetch(surface, ivec2(gl_FragCoord.xy), 0);
    float scale    = scene.exposure / ptRadianceScale(scene.exposure);

    vec3 light = pixel.rgb * scale;

    if(material.a>0.5 && scene.underWater==0) {
      const vec3 luma = vec3(0.2126, 0.7152, 0.0722);

      vec3  fill = scene.ambient * scene.exposure;
      float gap  = max(0.03 - dot(light, luma), 0.0);
      float k    = min(1.0, 0.5 * gap / max(dot(fill, luma), 1e-6));

      light += fill * k;
      }

    outColor = vec4(light * ptDiffuseFactor(material), 1.0);



   // outColor = vec4(pixel.rgb * ptDiffuseFactor(material) * scale, 1.0);

  #else
    outColor = pixel;
  #endif
  }
