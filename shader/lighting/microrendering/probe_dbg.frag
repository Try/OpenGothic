#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"

layout(binding = 0, std140) uniform UboScene { SceneDesc scene; };
#if defined(FINE)
#include "lighting/microrendering/fine_probe.glsl"
layout(binding = 3) uniform sampler2D diffuse;
layout(binding = 4) uniform sampler2D skyLut;
#else
#include "lighting/microrendering/core_probe.glsl"
layout(binding = 1, std430) readonly buffer Probes { CoreProbe probes[]; };
#endif

layout(location = 0) in vec3 proxy;
layout(location = 1) flat in vec4 sphere;
layout(location = 2) flat in uint surfaceIndex;
layout(location = 0) out vec4 outColor;

void main() {
  const vec3 view = normalize(proxy * sphere.w + (sphere.xyz - scene.camPos));
  // Trace in local coordinates from before the proxy on both cube faces.
  const vec3 origin = proxy - view * 3.0;
  const float t     = rayIntersect(origin, view, 1.0);
  if(t < 0.0)
    discard;

  const vec3 direction = origin + view * t;
  const vec4 clip      = scene.viewProject * vec4(sphere.xyz + direction * sphere.w, 1.0);
  if(clip.z < 0.0 || clip.w <= 0.0)
    discard;
  gl_FragDepth = clip.z / clip.w;

#if defined(FINE)
  const uint  sampleId   = probeSampleIndex(direction);
  const ivec2 pixel      = probeSamplePixel(surfaceIndex, sampleId, uint(textureSize(diffuse, 0).x));
  const vec4  sampleData = texelFetch(diffuse, pixel, 0);
  vec3        color      = sampleData.rgb;
  if(sampleData.a == 0.0) {
    const vec3 rayDir = probeSampleVector(sampleId);
    color = textureSkyLUT(skyLut, vec3(0, RPlanet, 0), rayDir, scene.sunDir) * scene.GSunIntensity * scene.exposure;
    }
#else
  const ivec3 side  = ivec3(greaterThanEqual(direction, vec3(0.0)));
  const vec3  w     = direction * direction;
  const vec3  color = (probes[surfaceIndex].irradiance[0][side.x].rgb * w.x +
                       probes[surfaceIndex].irradiance[1][side.y].rgb * w.y +
                       probes[surfaceIndex].irradiance[2][side.z].rgb * w.z) * scene.exposure;
#endif
  outColor = vec4(color, 1.0);
  }
