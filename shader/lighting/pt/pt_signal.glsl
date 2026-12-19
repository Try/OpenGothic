#ifndef PT_SIGNAL_GLSL
#define PT_SIGNAL_GLSL

#include "lighting/tonemapping.glsl"

float ptRadianceScale(float exposure) {
  return exposure;
}

vec3 ptDiffuseFactor(vec4 surface) {
  return surface.a>0.5 ? textureAlbedo(surface.rgb) : vec3(1.0);
  }

#endif
