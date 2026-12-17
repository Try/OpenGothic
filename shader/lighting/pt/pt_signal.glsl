#ifndef PT_SIGNAL_GLSL
#define PT_SIGNAL_GLSL

#include "lighting/tonemapping.glsl"

// Keep RELAX's FP16 second moments in range, independently of camera exposure.
const float PtRadianceScale = 1.0 / 262144.0;

vec3 ptDiffuseFactor(vec4 surface) {
  return surface.a>0.5 ? textureAlbedo(surface.rgb) : vec3(1.0);
  }

#endif
