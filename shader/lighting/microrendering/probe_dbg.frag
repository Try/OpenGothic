#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/microrendering.glsl"
#include "lighting/microrendering/fine_probe.glsl"

layout(binding = 0, std140) uniform UboScene { SceneDesc scene; };
layout(binding = 6, std430) readonly buffer Probes { uint numProbes; probe probes[]; };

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

  const vec4 basis = vec4(probeShBasis(0u, direction), probeShBasis(1u, direction),
                          probeShBasis(2u, direction), probeShBasis(3u, direction));
  const vec3 color = vec3(dot(probes[surfaceIndex].sh2R, basis),
                          dot(probes[surfaceIndex].sh2G, basis),
                          dot(probes[surfaceIndex].sh2B, basis));
  outColor = vec4(max(color, vec3(0)) * scene.exposure, 1.0);
  }
