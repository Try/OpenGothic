#ifndef PT_SIGNAL_GLSL
#define PT_SIGNAL_GLSL

#include "lighting/tonemapping.glsl"

const float PtSkyDepth = 1e6;

// Lighting, denoiser guides and upsampling must use the same full-resolution pixel.
ivec2 ptFullPixel(ivec2 cell, ivec2 fullSize, ivec2 lightSize) {
  return ((2*cell+1)*fullSize)/(2*lightSize);
  }

//Get the horizontal checkerboard offset for the current row and frame
int ptCheckerOffset(int y, uint frameId) {
  return int((uint(y) + frameId) % 2u);
  }

float ptRadianceScale(float exposure) {
  return exposure;
}

vec3 ptDiffuseFactor(vec4 surface) {
  // Water stores the square root of the linear material factor in RGBA8.
  return surface.a>0.5 ? textureAlbedo(surface.rgb) : max(surface.rgb*surface.rgb, vec3(0.002));
  }

#endif
