#ifndef PT_SIGNAL_GLSL
#define PT_SIGNAL_GLSL

#include "lighting/tonemapping.glsl"

float ptRadianceScale(float exposure) {
  return exposure;
}

vec3 ptDiffuseFactor(vec4 surface) {
  // Water stores the square root of the linear material factor in RGBA8.
  return surface.a>0.5 ? textureAlbedo(surface.rgb) : max(surface.rgb*surface.rgb, vec3(0.002));
  }

#endif
