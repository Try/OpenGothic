#ifndef PATHTRACE_COMMON_GLSL
#define PATHTRACE_COMMON_GLSL

#include "random.glsl"

const float TMax = 500*100;

struct HitResolve {
  vec4  diff;
  vec3  norm;
  float rayT;
  bool  water;
  };

#if defined(PT_INGAME)
mat2x3 originGrad;
mat2x3 directionGrad;

float ptWaterEta(bool underWater) {
  const float ior = 1.333;
  return underWater ? ior : 1.0 / ior;
  }

vec3 ptPosition(uint id, uint index) {
  uint at = index*9;
  return vec3(vbo[nonuniformEXT(id)].vert[at], vbo[nonuniformEXT(id)].vert[at+1],
              vbo[nonuniformEXT(id)].vert[at+2]);
  }
#endif

float rayPathTextureLOD(float dist, vec3 dir, vec3 norm) {
  dist /= 500.0;
  float mip = 0;
  mip += log2(dist);
  mip -= log2(abs(dot(dir, norm)));
  return mip;
  }

float rayQueryProceedShadow(const vec3 rayOrigin, const vec3 rayDirection, float tMax, inout Random rngState) {
#if defined(PT_INGAME)
  uint  flags = RayFlagsShadow;
#else
  // CullBack due to vegetation
  uint  flags = gl_RayFlagsSkipAABBEXT | gl_RayFlagsCullBackFacingTrianglesEXT;
#endif
  float tMin  = 1;
  if(tMax<=tMin)
    return 1;

  rayQueryEXT rayQuery;
  rayQueryInitializeEXT(rayQuery, topLevelAS, flags, CM_ShadowCaster,
                        rayOrigin, tMin, rayDirection, tMax);
  rayQueryProceedAlphaTest(rayQuery);
  if(rayQueryGetIntersectionTypeEXT(rayQuery, true) == gl_RayQueryCommittedIntersectionNoneEXT)
    return 1;
  return 0;
  }

float rayQueryProceedShadow(const vec3 rayOrigin, const vec3 rayDirection, inout Random rngState) {
  return rayQueryProceedShadow(rayOrigin, rayDirection, TMax, rngState);
  }

HitResolve rayQueryProceedPrimary(const vec3 rayOrigin, const vec3 rayDirection, float mipOverride, uint mask, inout Random rngState, int bounce) {
    // CullBack due to vegetation
    uint  flags = gl_RayFlagsSkipAABBEXT | gl_RayFlagsCullBackFacingTrianglesEXT;
#if defined(PT_INGAME)
    float tMin  = bounce == 0?0:0.1;
#else
    float tMin  = 0;
#endif
    rayQueryEXT rayQuery;
    rayQueryInitializeEXT(rayQuery, topLevelAS, flags, mask,
                          rayOrigin, tMin, rayDirection, TMax);

#if defined(PT_INGAME)
    const int firstIndirectLimit = 3;
    const int laterIndirectLimit = 0;
    const int maxIter = bounce==0 ? -1 : (bounce==1 ? firstIndirectLimit : laterIndirectLimit);
    rayQueryProceedAlphaTest(rayQuery, maxIter);
#else
    rayQueryProceedAlphaTest(rayQuery);
#endif

    HitResolve ret;
    if(rayQueryGetIntersectionTypeEXT(rayQuery, true) == gl_RayQueryCommittedIntersectionNoneEXT) {
      ret.rayT  = TMax;
      ret.diff  = vec4(0);
      ret.norm  = vec3(0);
      ret.water = false;
      return ret;
  }

  const HitDesc hit = pullCommittedHitDesc(rayQuery);

  const float rayT   = rayQueryGetIntersectionTEXT(rayQuery, true);
  const bool  face   = !(rayQueryGetIntersectionFrontFaceEXT(rayQuery, true)); //NOTE: not working on vegetation

  const uvec3 index  = pullTriangleIds(hit.bucketId,hit.primitiveId);

  const vec2  uv0    = pullTexcoord(hit.vboId,index.x);
  const vec2  uv1    = pullTexcoord(hit.vboId,index.y);
  const vec2  uv2    = pullTexcoord(hit.vboId,index.z);

  const vec3  nr0    = pullNormal(hit.vboId,index.x);
  const vec3  nr1    = pullNormal(hit.vboId,index.y);
  const vec3  nr2    = pullNormal(hit.vboId,index.z);

  const vec3  b      = hit.baryCoord;
  vec2  uv     = (b.x*uv0 + b.y*uv1 + b.z*uv2);
  vec3        norm   = (b.x*nr0 + b.y*nr1 + b.z*nr2);

#if defined(PT_INGAME)
  ivec2 texAniMapDirPeriod = bucket[hit.bucketId].texAniMapDirPeriod;

   vec2 texAnim = vec2(0);
  {
    // FIXME: this not suppose to run for every-single material
    if(texAniMapDirPeriod.x!=0) {
      uint fract = scene.tickCount32 % abs(texAniMapDirPeriod.x);
      texAnim.x  = float(fract)/float(texAniMapDirPeriod.x);
      }
    if(texAniMapDirPeriod.y!=0) {
      uint fract = scene.tickCount32 % abs(texAniMapDirPeriod.y);
      texAnim.y  = float(fract)/float(texAniMapDirPeriod.y);
      }
  }
  uv = uv + texAnim;
#endif

  const mat3x3 matrix = mat3x3(rayQueryGetIntersectionObjectToWorldEXT(rayQuery, true));
  norm = normalize(matrix*norm);

  const float mip    = mipOverride>=0 ? mipOverride : rayPathTextureLOD(rayT,rayDirection,norm);
  vec4 diff;
#if defined(PT_INGAME)
  if(mipOverride==0.0) {
    vec3 p0 = ptPosition(hit.vboId, index.x);
    vec3 p1 = ptPosition(hit.vboId, index.y);
    vec3 p2 = ptPosition(hit.vboId, index.z);

    // Intersect the camera ray differentials with the same triangle, even at UV seams.
    vec3 e1 = matrix * (p1 - p0);
    vec3 e2 = matrix * (p2 - p0);
    vec3 u  = cross(rayDirection, e2);
    vec3 v  = cross(e1, rayDirection);
    float det = dot(e1,u);
    mat2x3 dp = originGrad + rayT*directionGrad;
    mat2 duv = mat2(uv1-uv0, uv2-uv0) * (transpose(mat2x3(u,v)) * dp);
    duv *= abs(det)>1e-10 ? 1.0/det : 0.0;
    diff = textureGrad(sampler2D(textures[nonuniformEXT(hit.bucketId)], smp),uv,duv[0],duv[1]);
    } else
#endif
    diff = textureLod(sampler2D(textures[nonuniformEXT(hit.bucketId)], smp),uv,mip);

  ret.diff  = diff;
  ret.norm  = norm;
  ret.rayT  = face ? -rayT : rayT;
  ret.water = hit.water;
  return ret;
}

HitResolve rayQueryProceedPrimary(const vec3 rayOrigin, const vec3 rayDirection, float mipOverride, uint mask, inout Random rngState) {
  return rayQueryProceedPrimary(rayOrigin, rayDirection, mipOverride,  mask, rngState, 0);

 }

  
HitResolve rayQueryProceedPrimary(const vec3 rayOrigin, const vec3 rayDirection, float mipOverride, inout Random rngState, int bounces) {
  return rayQueryProceedPrimary(rayOrigin, rayDirection, mipOverride, 0xFF, rngState, bounces);
  }

HitResolve rayQueryProceedPrimary(const vec3 rayOrigin, const vec3 rayDirection, float mipOverride, inout Random rngState) {
  return rayQueryProceedPrimary(rayOrigin, rayDirection, mipOverride, 0xFF, rngState);
  }

vec3 randomizeRay(vec3 ray, float off, inout Random rngState) {
#if defined(PT_INGAME) || defined(SOFT_SHADOW)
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
#else
  return ray;
#endif
  }

#endif
