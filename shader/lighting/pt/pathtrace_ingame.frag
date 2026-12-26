#version 460

#define LOCAL_LIGHTS
#define PT_INGAME
#define NRD_GLSL
// NRD 4.18 uses HLSL [flatten], GLSL requires [[flatten]].
#define flatten [flatten]

#extension GL_EXT_control_flow_attributes : require

#include "lighting/rt/rt_common.glsl"
#include "lighting/lightstree/lights_common.glsl"
#include "lighting/pt/pt_signal.glsl"
#include "scene.glsl"
#include "NRD.hlsli"
#undef flatten

layout(std140, push_constant) uniform Push {
  uint  frameId;
  int   numBounces;
  ivec2 lightSize;
  };
layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };
layout(binding = 1) uniform sampler2D primaryNormal;
layout(binding = 3) uniform sampler2D skyLUT;
layout(binding = 5, std430) readonly buffer BVH {
  PTreeNode node[];
  } bvhData;
layout(binding = 12, std140) readonly buffer Bbo {
  Bucket bucket[];
  };
layout(binding = 13) uniform sampler2D primaryDepth;
layout(binding = 14) uniform sampler2D primaryMotion;
layout(binding = 15) uniform sampler2D primaryMaterial;

#include "water/gerstner_wave.glsl"
#include "lighting/pt/pathtrace_common.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outSurface;

float lightIntensityPT(const vec3 normal, const float distance, const vec3 ldir, const float lightRange) {
  if(distance<=0.0)
    return 0;

  const float r = 10.0;//fake radius to avoid too intensive light
  const float falloff = lightRange * lightRange /((distance + r) * (distance + r));
  const float lambert            = max(0.0, -dot(ldir, normal));

  return lambert * falloff * 0.25;
  }

float sampleDirectLight(vec3 norm, vec3 rayOrigin, vec3 rayDirection, bool shadowed, float softAngle, inout Random rngState) {
  float lamb  = max(dot(norm, rayDirection), 0);
  if(!shadowed || lamb==0)
    return lamb;
  vec3  shRay = randomizeRay(rayDirection, tan(softAngle), rngState);
  float shadow = rayQueryProceedShadow(rayOrigin, shRay, rngState);
  // float shadow = shadowFactor(rayOrigin);
  return (lamb * shadow);
  }

float samplePointLight(vec3 norm, vec3 rayOrigin, vec3 lightPos, float range, bool shadowed, float softAngle, inout Random rngState) {
  const vec3    ldir         = lightPos - rayOrigin;
  const float   dirLength    = length(ldir);
  const vec3    rayDirection = ldir/dirLength;
  //conservative value, empirically chosen to be small enough to preserve intensity
  const float   threshold    = 0.005;
  const float   intensity    = lightIntensityPT(norm, dirLength, -rayDirection, range);
  if(!shadowed || intensity<=0)
    return intensity;

  float rayDistance = dirLength - range*0.0375; //NOTE: padding of ~3%, in case if light inside wall
  if(rayDistance<=0)
    return intensity;

  // Russian Roulette

  float prob = min(intensity / threshold, 1.0);

  if(randf(rngState) >= prob)
    return 0;

  const vec3 shRay  = randomizeRay(rayDirection, 0.0375, rngState);
  float      shadow = rayQueryProceedShadow(rayOrigin, shRay, rayDistance, rngState);
  return (intensity / prob * shadow);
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
    const float     wLeft  = bvhLightsNodeWeight(rayOrigin, norm, n.centerL, n.weightL, n.boundsL);
    const float     wRight = bvhLightsNodeWeight(rayOrigin, norm, n.centerR, n.weightR, n.boundsR);
    const float     total  = wLeft + wRight;
    if(total<=0.0)
      return vec3(0);
    const float pLeft  = wLeft /total;
    const float pRight = wRight/total;
    if(key < pLeft || wRight==0.0) {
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

vec3 pathSky(vec3 pos, vec3 dir) {
  vec3 sky = textureSkyLUT(skyLUT, vec3(0,RPlanet+max(pos.y*0.01,0),0), dir, scene.sunDir) * scene.GSunIntensity;
  return sky + vec3(0.3, 0.26, 1)*0.15; // HACK for the night sky
  }

vec3 pathDirect(vec3 normal, vec3 pos, inout Random rngState) {
  vec3  direct = vec3(0);
  direct += sampleDirectLight(normal, pos, scene.sunDir, true, 0.54*M_PI/180.0, rngState) * scene.sunColor;
if(scene.isNight > 0.0)
  direct += sampleDirectLight(normal, pos, normalize(vec3(-1,1,0)), true, 0.56*M_PI/180.0, rngState)
  * (vec3(0.3, 0.26, 1)*GMoonIntensity) * scene.isNight;
#if defined(LOCAL_LIGHTS)
  direct += sampleLocalLight(normal, pos, rngState) * (max(1.0, scene.exposure) / scene.exposure);
#endif
  return direct*Fd_Lambert;
  }

float waterDirections(vec3 wi, vec3 plane, float eta, out vec3 refl, out vec3 refr) {
  refl = reflect(wi,plane);
  refr = refract(wi,plane,eta);
  float cosT = -dot(refr,plane);
  if(cosT<=0.0)
    return 1.0;

  // Both directions are known, so Fresnel needs no extra square root.
  vec2 a = dot(refl,plane)*vec2(eta,1.0);
  vec2 b = cosT*vec2(1.0,eta);
  vec2 r = (a-b)/(a+b);
  return 0.5*dot(r,r);
  }

void scatterWater(inout vec3 origin, inout vec3 dir, inout bool below, vec3 normal, inout Random rng) {
  vec3 plane = faceforward(normal,dir,normal);
  vec3 refl, refr;
  float f = waterDirections(dir,plane,ptWaterEta(below),refl,refr);
  bool path = f>=1.0 || randf(rng)<f;
  dir         = path ? refl : refr;
  origin     += plane*(path ? 0.125 : -0.125);
  below       = path ? below : !below;
  }

// Keep the material stable across frames even though only one path is shaded.
HitResolve traceWater(HitResolve surface, inout vec3 origin, inout vec3 dir, inout bool below,
                      vec3 tint, float waveMaxAmplitude, inout Random rng) {
  vec3  pos   = origin + dir*surface.rayT;
  vec3  wi    = dir;
  vec3  plane = faceforward(surface.norm,wi,surface.norm);
  float eta   = ptWaterEta(below);

  mat2x3 dd = directionGrad;
  mat2x3 dp = originGrad + surface.rayT*dd;
  for(int j=0; j<2; ++j)
    originGrad[j] = dp[j] - wi*(dot(plane,dp[j])/min(dot(plane,wi),-1e-5));
  vec3 lx = originGrad[0], ly = originGrad[1];
  float minLength = max(length(lx), length(ly));
  Wave wx = wave(pos, minLength, waveIterationsHigh, waveAmplitude(waveMaxAmplitude));

  vec3 n = faceforward(wx.normal, wi, wx.normal);


  vec3 refl, refr;
  //use wave normal for reflections and refractions
  float f        = waterDirections(wi,n,eta,refl,refr);
  int   selected = f>=1.0 || randf(rng)<f ? 0 : 1;
  vec3  factor   = vec3(0);
  HitResolve result;

  for(int i=0; i<2; ++i) {
    float weight = i==0 ? f : 1.0-f;
    if(weight<=0.0)
      continue;

    vec3 wo = i==0 ? refl : refr;
    for(int j=0; j<2; ++j) {
      vec3 d = dd[j];
      directionGrad[j] = i==0 ? reflect(d,plane) : eta*(d - plane*(dot(d,wo)/min(dot(plane,wo),-1e-5)));
      }

    // Start on the outgoing side to avoid re-hitting the same triangle at t=0.
    vec3 start = pos + plane*(i==0 ? 0.125 : -0.125);
    HitResolve hit = rayQueryProceedPrimary(start,wo,0.0,rng,1);
    if(i==selected) {
      result = hit;
      origin = start;
      dir    = wo;
      }

    vec3 albedo = vec3(1);
    if(hit.rayT!=TMax) {
      bool inWater = i==0 ? below : !below;
      if(inWater)
        albedo *= waterTransmittance(abs(hit.rayT));
      if(!hit.water)
        albedo *= min(textureAlbedo(hit.diff.rgb),0.95);
      }
    factor += weight*albedo;
    }

  // Quantize before demodulation so pt_compose.frag restores the exact same factor.
  vec3 material = round(sqrt(clamp(tint*factor,0.0,1.0))*255.0)/255.0;
  outSurface = vec4(material,0.0);
  if(selected==1)
    below = !below;
  return result;
  }

vec3 pathtrace(vec3 rayOrigin, vec3 rayDirection, HitResolve hit, ivec2 pixel, out float hitDist) {
  Random rngState   = srand(uvec2(pixel), scene.tickCount32);
  vec3   thruput    = vec3(1);
  vec3   color      = vec3(0);
  bool   underWater = (scene.underWater!=0);
  hitDist    = NRD_FP16_MAX;
  outSurface = hit.water ? vec4(1,1,1,0) : vec4(hit.diff.rgb,1);

  for(int bounce=0; bounce<numBounces; ++bounce) {
    if(bounce>0) {
      float prob = min(max(thruput.r, max(thruput.g, thruput.b)), 1.0);
      if(randf(rngState)>=prob)
        break;
      thruput /= prob;
      hit = rayQueryProceedPrimary(rayOrigin, rayDirection, -1.0, rngState, bounce);
      } else if(hit.water && numBounces>=2) {
      if(underWater)
        thruput *= waterTransmittance(hit.rayT);
      thruput *= WaterAlbedo;
      float waveMaxAmplitude = texelFetch(primaryMotion,pixel,0).w;
      hit = traceWater(hit,rayOrigin,rayDirection,underWater,thruput,waveMaxAmplitude,rngState);
      ++bounce;
      }

    if(hit.rayT<0) {
      hit.rayT = abs(hit.rayT); // backfaces are fine for PT
      hit.norm = -hit.norm;
      }

    if(hit.rayT==TMax) {
      color += thruput*pathSky(rayOrigin,rayDirection);
      break;
      }

    if(bounce==1)
      hitDist = hit.rayT;

    if(underWater) {
      thruput *= waterTransmittance(hit.rayT);
      }

    if(hit.water) {
      rayOrigin += rayDirection*hit.rayT;
      scatterWater(rayOrigin,rayDirection,underWater,hit.norm,rngState);
      thruput *= WaterAlbedo;
      continue;
      }

    rayOrigin    = (rayOrigin + rayDirection * hit.rayT);
    rayDirection = randCosWeightedHemisphereDirection(hit.norm, rngState);
    vec3 albedo  = textureAlbedo(hit.diff.rgb);
    if(bounce > 0) {
      float peak = max(albedo.r, max(albedo.g, albedo.b));
      albedo *= 0.95 / max(peak, 0.95);
      }
    thruput     *= albedo;

    color += thruput*pathDirect(hit.norm,rayOrigin,rngState);
    }

  return color;
  }

void main() {
  // RELAX expects alternating samples packed into the left half of the texture.
  ivec2 cell = ivec2(gl_FragCoord.xy);
  cell.x = min(2*cell.x + ptCheckerOffset(cell.y,frameId), lightSize.x-1);
  ivec2 fullSize = textureSize(primaryDepth,0);
  ivec2 pixel    = ptFullPixel(cell,fullSize,lightSize);
  float z        = texelFetch(primaryDepth,pixel,0).x;
  if(z>=PtSkyDepth)
    discard;

  vec2 uv         = (vec2(pixel)+0.5)/vec2(fullSize);
  vec4 s          = scene.viewProjectLwcInv * vec4(uv*2.0-1.0,0.0,1.0);
  vec3 nearOffset = s.xyz/s.w;
  vec3 dir        = normalize(nearOffset);
  float nearZ     = (scene.project * vec4(mat3(scene.view)*nearOffset,1.0)).w;
  vec4 normal     = texelFetch(primaryNormal,pixel,0);

  HitResolve hit;
  hit.diff     = texelFetch(primaryMaterial,pixel,0);
  hit.norm     = normalize(normal.xyz);
  hit.rayT     = max(0.0,(z/nearZ-1.0)*length(nearOffset));
  hit.water    = normal.w>0.5;

  // Adjacent fragments in the packed image are two lighting pixels apart.
  vec3 dx = scene.viewProjectLwcInv[0].xyz * (2.0/float(lightSize.x)/s.w);
  vec3 dy = scene.viewProjectLwcInv[1].xyz * (2.0/float(lightSize.y)/s.w);
  originGrad    = mat2x3(dx,dy);
  directionGrad = mat2x3(normalize(nearOffset+dx)-dir, normalize(nearOffset+dy)-dir);

  float hitDist;
  vec3 lighting = pathtrace(scene.camPos + nearOffset, dir, hit, pixel, hitDist);
  lighting *= ptRadianceScale(scene.exposure) / ptDiffuseFactor(outSurface);
  outColor = RELAX_FrontEnd_PackRadianceAndHitDist(lighting, hitDist, true);
  }
