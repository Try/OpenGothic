#ifndef RT_COMMON_GLSL
#define RT_COMMON_GLSL

#if defined(RAY_QUERY)
#extension GL_EXT_ray_query                   : enable
#extension GL_EXT_ray_flags_primitive_culling : enable
#endif

#if defined(RAY_QUERY_AT)
#extension GL_EXT_nonuniform_qualifier : enable
#endif

#if defined(RAY_QUERY)
layout(binding = 6) uniform accelerationStructureEXT topLevelAS;
#endif
#if defined(RAY_QUERY_AT)
struct RtObjectDesc {
  uint bucketId;
  uint vboId;
  uint prevVboId;
  uint firstPrimitive;
  };
layout(binding = 7) uniform sampler smp;
layout(binding = 8) uniform texture2D textures[];
layout(binding = 9, std430) readonly buffer Vbo { float vert[]; } vbo[];
layout(binding = 10, std430) readonly buffer Ibo { uint index[]; } ibo[];
layout(binding = 11, std430) readonly buffer Desc { RtObjectDesc rtDesc[]; };
#endif

const uint CM_Opaque       = 0x1;
const uint CM_Transparent  = 0x2;
const uint CM_Water        = 0x4;

const uint CM_ShadowCaster = CM_Opaque | CM_Transparent;

#if defined(RAY_QUERY)
const uint RayFlagsShadow = gl_RayFlagsCullBackFacingTrianglesEXT | gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipAABBEXT;
#endif

struct HitDesc {
  uint bucketId;
  uint vboId;
  uint prevVboId;
  uint primitiveId;
  vec3 baryCoord;
  bool opaque;
  bool water;
  };

struct ResolvedHit {
  float t;
  uint  textureId;
  vec2  uv;
  vec3  normal;
  bool  frontFace;
  };

#if defined(RAY_QUERY_AT) || defined(SWRT)
vec4 sampleHitTexture(uint id, vec2 uv, float mip) {
  return textureLod(sampler2D(textures[nonuniformEXT(id)], smp), uv, mip);
  }
#endif

#if defined(SWRT)
#include "swrt/traverse.glsl"

bool rayQueryHasHit(in rayQuerySw rq) {
  return rq.closest.primitive != BVH_NullNode;
  }

ResolvedHit resolveCommittedHit(in rayQuerySw rq) {
  vec3 normal;
  vec2 uv;
  hitAttributes(rq.closest, rq.ray.dir, normal, uv);
  return ResolvedHit(rq.closest.t, hitBucketId(rq.closest), uv, normal, dot(normal, rq.ray.dir) < 0.0);
  }
#elif defined(RAY_QUERY)
bool rayQueryHasHit(in rayQueryEXT rq) {
  return rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionTriangleEXT;
  }
#endif

#if defined(RAY_QUERY_AT)
vec2 pullTexcoord(uint id, uint vboOffset) {
  float u = vbo[nonuniformEXT(id)].vert[vboOffset*9 + 6];
  float v = vbo[nonuniformEXT(id)].vert[vboOffset*9 + 7];
  return vec2(u,v);
  }

vec3 pullNormal(uint id, uint vboOffset) {
  float x = vbo[nonuniformEXT(id)].vert[vboOffset*9 + 3];
  float y = vbo[nonuniformEXT(id)].vert[vboOffset*9 + 4];
  float z = vbo[nonuniformEXT(id)].vert[vboOffset*9 + 5];
  return vec3(x,y,z);
  }

uvec3 pullTriangleIds(uint id, uint primitiveID) {
  uvec3 index;
  index.x = ibo[nonuniformEXT(id)].index[primitiveID*3+0];
  index.y = ibo[nonuniformEXT(id)].index[primitiveID*3+1];
  index.z = ibo[nonuniformEXT(id)].index[primitiveID*3+2];
  return index;
  }

HitDesc makeHitDesc(uint descId, uint primitive, vec2 bc) {
  const RtObjectDesc desc = rtDesc[descId];
  return HitDesc(desc.bucketId, desc.vboId, desc.prevVboId, primitive + (desc.firstPrimitive & 0x00FFFFFFu),
                 vec3(1.0 - bc.x - bc.y, bc), (desc.firstPrimitive & 0x01000000u) != 0u,
                 (desc.firstPrimitive & 0x02000000u) != 0u);
  }

HitDesc pullHitDesc(in rayQueryEXT rq) {
  const uint id = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, false) + rayQueryGetIntersectionGeometryIndexEXT(rq, false);
  return makeHitDesc(id, rayQueryGetIntersectionPrimitiveIndexEXT(rq, false), rayQueryGetIntersectionBarycentricsEXT(rq, false));
  }

HitDesc pullCommittedHitDesc(in rayQueryEXT rq) {
  const uint id = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true) + rayQueryGetIntersectionGeometryIndexEXT(rq, true);
  return makeHitDesc(id, rayQueryGetIntersectionPrimitiveIndexEXT(rq, true), rayQueryGetIntersectionBarycentricsEXT(rq, true));
  }

vec2 hitTexcoord(HitDesc hit, uvec3 index) {
  const uint id = hit.vboId;
  const vec3 b  = hit.baryCoord;
  return b.x * pullTexcoord(id, index.x) + b.y * pullTexcoord(id, index.y) + b.z * pullTexcoord(id, index.z);
  }

vec4 resolveHit(in rayQueryEXT rq) {
  const HitDesc hit = pullHitDesc(rq);
  const uvec3 index = pullTriangleIds(hit.bucketId, hit.primitiveId);
  return sampleHitTexture(hit.bucketId, hitTexcoord(hit, index), 0.0);
  }

ResolvedHit resolveCommittedHit(in rayQueryEXT rq) {
  const HitDesc hit   = pullCommittedHitDesc(rq);
  const uint    id    = hit.vboId;
  const uvec3   index = pullTriangleIds(hit.bucketId, hit.primitiveId);
  const vec3    b     = hit.baryCoord;
  const vec3    n     = b.x * pullNormal(id, index.x) + b.y * pullNormal(id, index.y) + b.z * pullNormal(id, index.z);
  const mat3 matrix = mat3(rayQueryGetIntersectionObjectToWorldEXT(rq, true));
  return ResolvedHit(rayQueryGetIntersectionTEXT(rq, true), hit.bucketId, hitTexcoord(hit, index), normalize(matrix * n),
                     rayQueryGetIntersectionFrontFaceEXT(rq, true));
  }

void rayQueryProceedAlphaTest(in rayQueryEXT rayQuery, int maxIter) {
  int tests = 0;
  while(rayQueryProceedEXT(rayQuery)) {
    const uint type = rayQueryGetIntersectionTypeEXT(rayQuery,false);
    if(type==gl_RayQueryCandidateIntersectionTriangleEXT) {
      // Once the budget is exhausted, treat the remaining candidates as opaque.
      if(maxIter<0 || tests<maxIter) {
        ++tests;
        if(resolveHit(rayQuery).a <= 0.5)
          continue;
        }
      rayQueryConfirmIntersectionEXT(rayQuery);
      }
    }
  }

void rayQueryProceedAlphaTest(in rayQueryEXT rayQuery) {
  rayQueryProceedAlphaTest(rayQuery, -1);
  }
#elif defined(RAY_QUERY)
void rayQueryProceedAlphaTest(in rayQueryEXT rayQuery) {
  rayQueryProceedEXT(rayQuery);
  }
#endif

#if defined(RAY_QUERY)
void rayQueryProceedShadow(in rayQueryEXT rayQuery) {
  rayQueryProceedAlphaTest(rayQuery);
  }
#endif

#endif
