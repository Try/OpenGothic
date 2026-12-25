#version 460

#define SOFT_SHADOW
#define LOCAL_LIGHTS
#define PT_INGAME
#define PT_NRD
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
layout(binding = 2) uniform texture2D irradiance;
layout(binding = 3) uniform sampler2D skyLUT;
layout(binding = 4) uniform sampler2D textureSm1;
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

  const float r = 10.0;//fake radius to avoid too intensive light
  const float falloff = lightRange * lightRange /((distance + r) * (distance + r));
  const float lambert            = max(0.0, -dot(ldir, normal));

  return lambert * falloff * 0.25;
  }

vec3 randomizeRay(vec3 ray, float off, inout Random rngState) {
#if !defined(SOFT_SHADOW)
  return ray;
#else
  // https://www.shadertoy.com/view/3sfBWs
  const vec2 blueNoiseInDisk[64] = vec2[64](
      vec2(0.478712,0.875764),
      vec2(-0.337956,-0.793959),
      vec2(-0.955259,-0.028164),
      vec2(0.864527,0.325689),
      vec2(0.209342,-0.395657),
      vec2(-0.106779,0.672585),
      vec2(0.156213,0.235113),
      vec2(-0.413644,-0.082856),
      vec2(-0.415667,0.323909),
      vec2(0.141896,-0.939980),
      vec2(0.954932,-0.182516),
      vec2(-0.766184,0.410799),
      vec2(-0.434912,-0.458845),
      vec2(0.415242,-0.078724),
      vec2(0.728335,-0.491777),
      vec2(-0.058086,-0.066401),
      vec2(0.202990,0.686837),
      vec2(-0.808362,-0.556402),
      vec2(0.507386,-0.640839),
      vec2(-0.723494,-0.229240),
      vec2(0.489740,0.317826),
      vec2(-0.622663,0.765301),
      vec2(-0.010640,0.929347),
      vec2(0.663146,0.647618),
      vec2(-0.096674,-0.413835),
      vec2(0.525945,-0.321063),
      vec2(-0.122533,0.366019),
      vec2(0.195235,-0.687983),
      vec2(-0.563203,0.098748),
      vec2(0.418563,0.561335),
      vec2(-0.378595,0.800367),
      vec2(0.826922,0.001024),
      vec2(-0.085372,-0.766651),
      vec2(-0.921920,0.183673),
      vec2(-0.590008,-0.721799),
      vec2(0.167751,-0.164393),
      vec2(0.032961,-0.562530),
      vec2(0.632900,-0.107059),
      vec2(-0.464080,0.569669),
      vec2(-0.173676,-0.958758),
      vec2(-0.242648,-0.234303),
      vec2(-0.275362,0.157163),
      vec2(0.382295,-0.795131),
      vec2(0.562955,0.115562),
      vec2(0.190586,0.470121),
      vec2(0.770764,-0.297576),
      vec2(0.237281,0.931050),
      vec2(-0.666642,-0.455871),
      vec2(-0.905649,-0.298379),
      vec2(0.339520,0.157829),
      vec2(0.701438,-0.704100),
      vec2(-0.062758,0.160346),
      vec2(-0.220674,0.957141),
      vec2(0.642692,0.432706),
      vec2(-0.773390,-0.015272),
      vec2(-0.671467,0.246880),
      vec2(0.158051,0.062859),
      vec2(0.806009,0.527232),
      vec2(-0.057620,-0.247071),
      vec2(0.333436,-0.516710),
      vec2(-0.550658,-0.315773),
      vec2(-0.652078,0.589846),
      vec2(0.008818,0.530556),
      vec2(-0.210004,0.519896)
      );

  // get a blue noise sample position
  vec2 samplePos = blueNoiseInDisk[wangHash(rngState.state)%blueNoiseInDisk.length()];
  samplePos *= off; //tan(angle);

  vec3  r  = normalize(vec3(0,0,1) + vec3(samplePos,0));

  vec3  uu = normalize( cross( ray, vec3(0.0,1.0,1.0) ) );
  vec3  vv = normalize( cross( uu, ray ) );

  return vec3( r.x*uu + r.y*vv + r.z*ray );
#endif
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
  float f = waterDirections(dir,plane,below ? IorAir : IorWater,refl,refr);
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
  float eta   = below ? IorAir : IorWater;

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
