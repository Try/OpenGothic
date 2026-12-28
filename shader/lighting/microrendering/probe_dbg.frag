#version 450

#extension GL_GOOGLE_include_directive : enable

#include "common.glsl"
#include "scene.glsl"
#include "lighting/microrendering/microrendering.glsl"
#include "lighting/microrendering/samples.glsl"

layout(binding = 0, std140) uniform UboScene { SceneDesc scene; };
layout(binding = 3) uniform sampler2D gbufDiff;
layout(binding = 4) uniform sampler2D skyLut;
layout(binding = 5, std430) readonly buffer b5 { SurfelArrayHeader surfelHeader; surfel surfels[]; };
layout(binding = 6, std430) readonly buffer b6 { uint numProbes; probe probes[]; };
layout(push_constant, std140) uniform Push { int viewMode; };

layout(location = 0) in vec3 proxy;
layout(location = 1) flat in vec4 sphere;
layout(location = 2) flat in uint surfaceIndex;
layout(location = 0) out vec4 outColor;

void main() {
  if(viewMode == 1) {
    const float r2 = dot(proxy.xy, proxy.xy);
    if(r2 > 1.0)
      discard;
    vec3 color = (surfels[surfaceIndex].flags & SurfelFresh) != 0u ? vec3(0.1, 1.0, 0.05) : vec3(0.05, 0.65, 1.0);
    if(surfels[surfaceIndex].weight <= 0.0)
      color = vec3(1.0, 0.0, 0.6);
    gl_FragDepth = gl_FragCoord.z;
    outColor = vec4(color * (1.0 - 0.8 * smoothstep(0.45, 1.0, r2)), 1.0);
    return;
    }

  const vec3 view = normalize(proxy * sphere.w + (sphere.xyz - scene.camPos));
  // Trace in local coordinates from before the proxy on both cube faces.
  const vec3 origin = proxy - view * 3.0;
  const float t = rayIntersect(origin, view, 1.0);
  if(t < 0.0)
    discard;

  const vec3 direction = origin + view * t;
  const vec4 clip      = scene.viewProject * vec4(sphere.xyz + direction * sphere.w, 1.0);
  if(clip.z < 0.0 || clip.w <= 0.0)
    discard;
  gl_FragDepth = clip.z / clip.w;

  if(viewMode == 0) {
    const uvec2 pixel = samplePixel(normalize(direction));
    const uint  tile  = surfaceIndex;
    const ivec2 texel = probeTilePixel(tile, pixel, uint(textureSize(gbufDiff, 0).x));
    const vec4  data  = texelFetch(gbufDiff, texel, 0);
    vec3 color = data.rgb;
    if(data.a == 0.0) {
      const vec3 ray = sampleDirection(pixel);
      color = textureSkyLUT(skyLut, vec3(0, RPlanet, 0), ray, scene.sunDir) * scene.GSunIntensity * scene.exposure;
      }
    outColor = vec4(color, 1.0);
    return;
    }

  const vec4 disabled = vec4(0.6, 0.0, 1.0, 1.0);
  const vec4 basis = probeSh2Basis(direction);
  if((probes[surfaceIndex].bits & BAD_BIT) != 0u) {
    outColor = disabled;
    return;
    }
  const vec3 color = vec3(dot(probes[surfaceIndex].sh2R, basis),
                          dot(probes[surfaceIndex].sh2G, basis),
                          dot(probes[surfaceIndex].sh2B, basis));
  outColor = vec4(max(color, vec3(0)) * scene.exposure, 1.0);
  }
