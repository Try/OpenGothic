//This shader composes the image after denoising
#version 450

#extension GL_ARB_separate_shader_objects : enable

#include "scene.glsl"
#include "lighting/pt/pt_signal.glsl"

layout(push_constant) uniform Push {
  uint frameId;
  };
layout(binding = 0) uniform sampler2D lighting;
layout(binding = 1, std140) readonly buffer UboScene {
  SceneDesc scene;
  };
layout(binding = 2) uniform sampler2D surface;
layout(binding = 3) uniform sampler2D primaryNormal;
layout(binding = 4) uniform sampler2D primaryDepth;
layout(binding = 5) uniform sampler2D lightDepth;
layout(binding = 6) uniform sampler2D waterFactor;

layout(location = 0) out vec4 outColor;

vec3 waterMaterial(ivec2 cell) {
  if((cell.x & 1)==ptCheckerOffset(cell.y,frameId))
    return ptDiffuseFactor(texelFetch(waterFactor,ivec2(cell.x/2,cell.y),0));

  // The reflected and refracted materials are only known at traced cells.
  const ivec2 offsets[4] = {ivec2(1,0), ivec2(-1,0), ivec2(0,1), ivec2(0,-1)};
  ivec2 size = textureSize(lighting,0);
  vec3  sum  = vec3(0);
  float hits = 0.0;
  for(int i=0; i<4; ++i) {
    ivec2 p = cell + offsets[i];
    if(any(lessThan(p,ivec2(0))) || any(greaterThanEqual(p,size)))
      continue;
    vec4 m = texelFetch(waterFactor,ivec2(p.x/2,p.y),0);
    if(m.a<0.5) {
      sum += ptDiffuseFactor(m);
      hits += 1.0;
      }
    }
  return hits>0.0 ? sum/hits : vec3(0.25);
  }

vec3 lightTap(ivec2 cell, bool water) {
  vec3 light = texelFetch(lighting,cell,0).rgb;
  if(water)
    light *= waterMaterial(cell);
  return light;
  }

//from lower light resolution to full
vec3 restoreLight(ivec2 pixel) {
  float z = texelFetch(primaryDepth,pixel,0).x;
  if(z>=PtSkyDepth)
    return vec3(0);

  vec4  n         = texelFetch(primaryNormal,pixel,0);
  ivec2 fullSize  = textureSize(primaryDepth,0);
  ivec2 lightSize = textureSize(lighting,0);
  if(all(equal(fullSize,lightSize)))
    return lightTap(pixel,n.w>0.5);

  vec2  coord = (vec2(pixel)+0.5)*vec2(lightSize)/vec2(fullSize)-0.5;
  ivec2 base  = ivec2(floor(coord));
  vec2  f     = fract(coord);
  vec3  sum   = vec3(0);
  float mass  = 0.0;
  float invZ  = 1.0/max(2.0,0.015*abs(z));
  for(int y=0; y<2; ++y) {
    for(int x=0; x<2; ++x) {
      ivec2 q = clamp(base+ivec2(x,y),ivec2(0),lightSize-1);
      vec4 n2 = texelFetch(primaryNormal,ptFullPixel(q,fullSize,lightSize),0);
      float d = (texelFetch(lightDepth,q,0).x-z)*invZ;
      float k = max(0.0,dot(n.xyz,n2.xyz));
      // Weight neighboring samples by normal similarity and depth difference
      // Prevent blending between water and other surfaces
      k *= k;
      k *= k;
      float w = k*k * exp2(-d*d) * (n.w==n2.w ? 1.0 : 0.0);
      
      // Apply bilinear interpolation weights
      w *= (x==0 ? 1.0-f.x : f.x) * (y==0 ? 1.0-f.y : f.y);
      sum  += w * lightTap(q,n.w>0.5);
      mass += w;
      }
    }
  if(mass>0.001)  //averaging lighting of 4 neughboring pixelss
    return sum/mass;

  //Thin geometry may miss all four taps. Find the best matching neighbouring sample
  float best = 1e30;
  ivec2 pick = ivec2(-1);
  for(int y=-1; y<=1; ++y) {
    for(int x=-1; x<=1; ++x) {
      ivec2 q = clamp(ivec2(coord+0.5)+ivec2(x,y),ivec2(0),lightSize-1);
      float z2 = texelFetch(lightDepth,q,0).x;
      vec4  n2 = texelFetch(primaryNormal,ptFullPixel(q,fullSize,lightSize),0);
      //using heuristic to compute error
      float error = abs(z-z2)*invZ + 3.0*(1.0-dot(n.xyz,n2.xyz)) + 8.0*abs(n.w-n2.w) + 0.25*length(vec2(q)-coord);
      if(z2<PtSkyDepth && error<best) {
        best = error;
        pick = q;
        }
      }
    }
  return pick.x>=0 ? lightTap(pick,n.w>0.5) : vec3(0);
  }

void main() {
  ivec2 pixel    = ivec2(gl_FragCoord.xy);
  vec4  material = texelFetch(surface,pixel,0);
  vec3  light    = restoreLight(pixel);

  //add ambient to dark areas
  if(material.a>0.5 && scene.underWater==0) {
    const vec3 luma = vec3(0.2126, 0.7152, 0.0722);

    vec3  fill = scene.ambient * scene.exposure;
    const float threshold = 0.04;
    const float m = 0.6;//greater values add more light
    float gap  = max(threshold - dot(light, luma), 0.0);
    float k    = min(1.0, m * gap / max(dot(fill, luma), 1e-6));

    light += fill * k;
    }

  if(material.a>0.5)
    light *= ptDiffuseFactor(material);
  outColor = vec4(light,1.0);
  }
