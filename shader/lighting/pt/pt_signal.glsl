#ifndef PT_SIGNAL_GLSL
#define PT_SIGNAL_GLSL

#include "lighting/tonemapping.glsl"

// Preserve dim lighting at night while leaving headroom for RELAX's FP16 second moments.
float ptRadianceScale(float exposure) {
  return max(1.0 / 262144.0, exposure / 32.0);
  }

vec3 ptDiffuseFactor(vec4 surface) {
  return surface.a>0.5 ? textureAlbedo(surface.rgb) : vec3(1.0);
  }

#endif
