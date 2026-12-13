#ifndef MICRORENDERING_CORE_PROBE_GLSL
#define MICRORENDERING_CORE_PROBE_GLSL

struct CoreProbe {
  vec3  pos;
  float spacing;
  vec4  irradiance[3][2];
  };

#endif
