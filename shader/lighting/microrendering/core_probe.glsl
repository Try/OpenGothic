#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

const float CoreSpacing = 200.0;

struct CoreProbe {
  vec3  pos;
  float spacing;
  vec4  irradiance[3][2];
  };

vec3 coreGridBase(vec3 cameraPos, uvec3 gridSize) {
  return floor(cameraPos / CoreSpacing) - vec3(gridSize / 2u);
  }

uint coreGridIndex(uvec3 coord, uvec3 gridSize) {
  return coord.x + gridSize.x * (coord.y + gridSize.y * coord.z);
  }

#endif
