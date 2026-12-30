#version 460

#define RAY_QUERY
#define RAY_QUERY_AT

#define SOFT_SHADOW
// #define RESCALE
#define LOCAL_LIGHTS

#include "lighting/rt/rt_common.glsl"
#include "lighting/pt/pathtrace_common.glsl"
#include "lighting/lightstree/lights_common.glsl"
#include "lighting/tonemapping.glsl"
#include "scene.glsl"
#include "common.glsl"

const vec3  groundAlbedo = vec3(0.3f); // testing

layout(location = 0) in  vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(std140, push_constant) uniform Push {
  uint frameId;
  };
layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
layout(binding = 2) uniform texture2D irradiance;
layout(binding = 3) uniform sampler2D skyLUT;
layout(binding = 4) uniform sampler2D textureSm1;
layout(binding = 5, std430) readonly buffer BVH {
  PTreeNode node[];
  } bvhData;

vec3 skyIrradiance(vec3 n) {
  ivec3 d;
  d.x = n.x>=0 ? 1 : 0;
  d.y = n.y>=0 ? 1 : 0;
  d.z = n.z>=0 ? 1 : 0;

  n = n*n;

  vec3 ret = vec3(0);
  ret += texelFetch(irradiance, ivec2(0,d.x), 0).rgb * n.x;
  ret += texelFetch(irradiance, ivec2(1,d.y), 0).rgb * n.y;
  ret += texelFetch(irradiance, ivec2(2,d.z), 0).rgb * n.z;

  return ret;
  }

float shadowSample(in sampler2D shadowMap, vec2 shPos) {
  shPos.xy = shPos.xy*vec2(0.5,0.5)+vec2(0.5);
  return textureLod(shadowMap,shPos,0).r;
  }

float calcShadow(vec3 shPos1) {
  float sh1 = shadowSample(textureSm1,shPos1.xy);
  float v1  = (sh1 < shPos1.z) ? 1.0 : 0.0;
  return v1;
  }

float shadowFactor(vec3 pos) {
  vec4 shPos = scene.viewShadow[1]*vec4(pos,1);
  if(abs(shPos.x)>=shPos.w && abs(shPos.y)>=shPos.w)
    return 1;
  return calcShadow(shPos.xyz/shPos.w);
  }

float lightIntensityPT(const vec3 normal, const float distance, const vec3 ldir, const float lightRange) {
  if(distance<=0.0)
    return 0;

  const float normalizedDistance = lightRange / distance;
  const float falloff            = (normalizedDistance * normalizedDistance);
  const float lambert            = max(0.0, -dot(ldir, normal));

  return lambert * falloff * 0.25;
  }

float sampleDirectLight(vec3 norm, vec3 rayOrigin, vec3 rayDirection, bool shadowed, float softAngle, inout Random rngState) {
  vec3  shRay = randomizeRay(rayDirection, tan(softAngle), rngState);
  float lamb  = max(dot(norm, rayDirection), 0);
  if(!shadowed || lamb==0)
    return lamb;

  float shadow = rayQueryProceedShadow(rayOrigin, shRay, rngState);
  // float shadow = shadowFactor(rayOrigin);
  return (lamb * shadow);
  }

float samplePointLight(vec3 norm, vec3 rayOrigin, vec3 lightPos, float range, bool shadowed, float softAngle, inout Random rngState) {
  const vec3    ldir         = lightPos - rayOrigin;
  const float   dirLength    = length(ldir);
  const vec3    rayDirection = ldir/dirLength;
  const vec3    shRay        = randomizeRay(rayDirection, 0.0375, rngState);

  const float   intensity    = lightIntensityPT(norm, dirLength, -rayDirection, range);
  if(!shadowed || intensity<=0)
    return 0;

  float rayDistance = dirLength - range*0.0375; //NOTE: padding of ~3%, in case if light inside wall
  if(rayDistance<=0)
    return intensity;

  float shadow = rayQueryProceedShadow(rayOrigin, shRay, rayDistance, rngState);
  return (intensity * shadow);
  }

vec3 sampleLocalLight(vec3 norm, vec3 rayOrigin, inout Random rngState) {
  float pdf  = 1.0;
  float key  = randf(rngState);
  uint  node = 0 | BVH_BoxNode;

  while(true) {
    const uint type = bvhGetNodeType(node);
    if(type==BVH_LightNode) {
      // light
      break;
      }
    if(type!=BVH_BoxNode) {
      // something else
      return vec3(0);
      }

    const PTreeNode n      = bvhData.node[node & 0x0FFFFFFF];
    const float     wLeft  = bvhLightsNodeWeight(rayOrigin, norm, n.centerL, n.weightL);
    const float     wRight = bvhLightsNodeWeight(rayOrigin, norm, n.centerR, n.weightR);
    const float     pLeft  = wLeft /(wLeft + wRight);
    const float     pRight = wRight/(wLeft + wRight);
    if(key < pLeft) {
      pdf *= pLeft;
      node = n.ptrL;
      key = key/pLeft;
      } else {
      pdf *= pRight;
      node = n.ptrR;
      key = (key-pLeft)/pRight;
      }
    }

  // light
  PTreeNode n         = bvhData.node[node & 0x0FFFFFFF];
  vec3      color     = n.centerR;
  float     intensity = samplePointLight(norm, rayOrigin, n.centerL, n.weightR, true, 0, rngState);
  if(pdf < 0.001)
    return vec3(0); // numerically unstable + fireflys
  return (intensity * color) / pdf;
  }

vec4 pathtrace(vec3 rayOrigin, vec3 rayDirection) {
  const int numBounces = 5;

  Random rngState   = srand(uvec2(gl_FragCoord.xy), scene.tickCount32);
  vec3   thruput    = vec3(1);
  vec3   color      = vec3(0);
  bool   underWater = (scene.underWater!=0);
  float  depth      = 0;

  for(int bounce=0;; ++bounce) {
    if(dot(thruput*scene.GSunIntensity*scene.exposure, vec3(0.2126, 0.7152, 0.0722)) < 0.01)
      break;

    if(bounce>=numBounces) {
      // return 0.5*vec4(1,0,1,depth)*scene.GSunIntensity;
#if defined(RESCALE)
      // rescale to 100% thruput
      vec3 scale = 1.0-thruput;
      if(scale.r>0.01 && scale.g>0.01 && scale.b>0.01)
        return vec4(color/scale, depth);
#endif
      return vec4(color, depth);
      }

    HitResolve hit = rayQueryProceedPrimary(rayOrigin, rayDirection, (bounce==0 ? 0 : -1), rngState);
    if(bounce==0)
      depth = abs(hit.rayT);

    if(hit.rayT<0) {
      hit.rayT = abs(hit.rayT); // backfaces are fine for PT
      hit.norm = -hit.norm;
      }

    if(hit.rayT==TMax) {
      if(bounce==0)
        return vec4(0);

      vec3 sky = textureSkyLUT(skyLUT, vec3(0,RPlanet+max(rayOrigin.y*0.01,0),0), rayDirection, scene.sunDir) * scene.GSunIntensity;
      color += thruput*sky;
      color += thruput*(vec3(0.3, 0.26, 1)*0.15); //HACK for the night sky
      break;
      }

    if(underWater) {
      thruput *= waterTransmittance(hit.rayT);
      }

    if(hit.water) {
      const float ior  = (underWater ? IorAir : IorWater);
      const vec3  refl = reflect(rayDirection, hit.norm);
      const float f    = fresnel(refl,hit.norm,ior);
      const bool  path = (f>randf(rngState));

      rayOrigin    = (rayOrigin + rayDirection * hit.rayT);
      rayDirection = path ? refl : refract(rayDirection, hit.norm, ior);
      underWater   = path ? underWater : !underWater;
      thruput    *= WaterAlbedo;
      continue;
      }

    rayOrigin    = (rayOrigin + rayDirection * hit.rayT);
    rayDirection = randCosWeightedHemisphereDirection(hit.norm, rngState);
    vec3 albedo  = textureAlbedo(hit.diff.rgb);
    if(bounce>0)
      albedo = min(albedo, 0.95);
    thruput     *= albedo;
    //thruput    *= vec3(0.85); //snow
    //thruput    *= vec3(0.04); // asphalt
    //if(bounce>0)
    //  thruput *= groundAlbedo;
    //if(bounce>0)
    //  thruput    *= textureAlbedo(hit.diff.rgb);

    vec3  direct = vec3(0);
    direct += sampleDirectLight(hit.norm, rayOrigin, scene.sunDir, true, 0.54*M_PI/180.0, rngState) * scene.sunColor;
    //direct += sampleDirectLight(hit.norm, rayOrigin, normalize(vec3(-1,1,0)), false, 0.56*M_PI/180.0, rngState) * (vec3(0.3, 0.26, 1)*GMoonIntensity);
#if defined(LOCAL_LIGHTS)
    direct += sampleLocalLight(hit.norm, rayOrigin, rngState) * (max(1.0, scene.exposure) / scene.exposure);
#endif

    //if(bounce==0)
      color += thruput*direct*Fd_Lambert;

    if(bounce==0)
      ;//color += thruput*(hit.norm.y*0.25+0.75) * NightAmbient;
    }

  return vec4(color, depth);
  }

float nonLinearDepth(float d, vec3 clipInfo) {
  float near = 10.f;
  float far  = 100000.f;
  // return clipInfo[0]/(d*clipInfo[1]) - clipInfo[2]/clipInfo[1];
  if(d <= near)
    return 0.0;
  return (far / (far - near)) * (1.0 - (near / d));
  }

// halton low discrepancy sequence, from https://www.shadertoy.com/view/wdXSW8
vec2 halton(uint index) {
  const vec2 coprimes = vec2(2.0f, 3.0f);
  vec2 s = vec2(index, index);
  vec4 a = vec4(1,1,0,0);
  while(s.x > 0.0 && s.y > 0.0) {
    a.xy  = a.xy/coprimes;
    a.zw += a.xy*mod(s, coprimes);
    s = floor(s/coprimes);
    }
  return a.zw;
  }

void main() {
  const vec2 subpixel = (halton(srand(uvec2(gl_FragCoord.xy),frameId).state)-0.5) * scene.screenResInv;

  const mat4 inv = scene.viewProjectInv;
  const vec2 uv  = inUV + subpixel;
  const vec4 s   = inv*vec4(uv * 2.0 - 1.0, 0.0, 1);
  const vec4 e   = inv*vec4(uv * 2.0 - 1.0, 1.0, 1);

  const vec3 origin = s.xyz/s.w;
  const vec3 dir    = normalize(e.xyz/e.w - origin);

  const vec4 pt = pathtrace(origin, dir);
  if(pt.a==0)
    discard;

  outColor = vec4(pt.rgb * scene.exposure, 1.0/(frameId+1.0));
  gl_FragDepth = nonLinearDepth(pt.a, scene.clipInfo);
  }
