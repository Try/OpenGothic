#ifndef PATHTRACE_COMMON_GLSL
#define PATHTRACE_COMMON_GLSL

#include "random.glsl"

const float TMax = 500*100;

struct HitResolve {
  vec4  diff;
  vec3  norm;
  float rayT;
  bool  water;
#ifdef PT_NRD
  vec3  motion;
#endif
  };

#ifdef PT_NRD
mat2x3 originGrad;
mat2x3 directionGrad;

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



void rayQueryProceedAlphaTest(in rayQueryEXT rayQuery, inout Random rng, in int maxIter) {
  uint i = 0;
  while(rayQueryProceedEXT(rayQuery)) {

    const uint type = rayQueryGetIntersectionTypeEXT(rayQuery,false);
    if(type==gl_RayQueryCandidateIntersectionTriangleEXT) {

        if(maxIter != -1 && i > maxIter){
          rayQueryConfirmIntersectionEXT(rayQuery);
        continue;
      }

      const vec4 d = resolveHit(rayQuery);
      // const bool opaqueHit = (d.a>0.5);
      const bool opaqueHit = (d.a > randf(rng));
      if(opaqueHit)
        rayQueryConfirmIntersectionEXT(rayQuery);
      else
        i += 1;
      }
      
    }
  }

void rayQueryProceedAlphaTest(in rayQueryEXT rayQuery, inout Random rng) {
  rayQueryProceedAlphaTest(rayQuery, rng, -1);
  }




float rayQueryProceedShadow(const vec3 rayOrigin, const vec3 rayDirection, float tMax, inout Random rngState) {
#ifdef PT_INGAME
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
  rayQueryProceedAlphaTest(rayQuery,  rngState, -1);
  //rayQueryProceedAlphaTest(rayQuery, rngState);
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
    float tMin  = 0;

    rayQueryEXT rayQuery;
    rayQueryInitializeEXT(rayQuery, topLevelAS, flags, mask,
                          rayOrigin, tMin, rayDirection, TMax);

    int maxIter = -1;
    if (bounce == 1)//first indirect
      maxIter = 1;
    else if(bounce > 0)
      maxIter = 0;
    rayQueryProceedAlphaTest(rayQuery, rngState, maxIter);
    // rayQueryProceedAlphaTest(rayQuery, rngState);
    HitResolve ret;
  #ifdef PT_NRD
    ret.motion = vec3(0.0);
  #endif
    if(rayQueryGetIntersectionTypeEXT(rayQuery, true) == gl_RayQueryCommittedIntersectionNoneEXT) {
      ret.rayT  = TMax;
      ret.diff  = vec4(0);
      ret.norm  = vec3(0);
      ret.water = false;
      return ret;
  }

  const HitDesc hit = pullCommitedHitDesc(rayQuery);

  const float rayT   = rayQueryGetIntersectionTEXT(rayQuery, true);
  const bool  face   = !(rayQueryGetIntersectionFrontFaceEXT(rayQuery, true)); //NOTE: not working on vegetation

  const uvec3 index  = pullTrinagleIds(hit.bucketId,hit.primitiveId);

  const vec2  uv0    = pullTexcoord(hit.vboId,index.x);
  const vec2  uv1    = pullTexcoord(hit.vboId,index.y);
  const vec2  uv2    = pullTexcoord(hit.vboId,index.z);

  const vec3  nr0    = pullNormal(hit.vboId,index.x);
  const vec3  nr1    = pullNormal(hit.vboId,index.y);
  const vec3  nr2    = pullNormal(hit.vboId,index.z);

  const vec3  b      = hit.baryCoord;
  const vec2  uv     = (b.x*uv0 + b.y*uv1 + b.z*uv2);
  vec3        norm   = (b.x*nr0 + b.y*nr1 + b.z*nr2);

  const mat3x3 matrix = mat3x3(rayQueryGetIntersectionObjectToWorldEXT(rayQuery, true));
  norm = normalize(matrix*norm);

  const float mip    = mipOverride>=0 ? mipOverride : rayPathTextureLOD(rayT,rayDirection,norm);
  vec4 diff;
#ifdef PT_NRD
  if(mipOverride==0.0) {
    vec3 p0 = ptPosition(hit.vboId, index.x);
    vec3 p1 = ptPosition(hit.vboId, index.y);
    vec3 p2 = ptPosition(hit.vboId, index.z);

    if(hit.prevVboId!=uint(-1)) {
      // Skinned positions are in world space. NRD reprojects from current to previous.
      vec3 d0 = ptPosition(hit.prevVboId, index.x) - p0;
      vec3 d1 = ptPosition(hit.prevVboId, index.y) - p1;
      vec3 d2 = ptPosition(hit.prevVboId, index.z) - p2;
      ret.motion = b.x*d0 + b.y*d1 + b.z*d2;
      }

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

#endif
