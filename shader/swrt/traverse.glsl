#ifndef SWRT_TRAVERSE_GLSL
#define SWRT_TRAVERSE_GLSL

struct HitResult {
  float t;
  vec2  bc;
  uint  primitive;
  uint  bucket;
  };

uint hitBucketId(HitResult hit) {
  return hit.bucket & 0xFFFFu;
  }

bool hitIsOpaque(HitResult hit) {
  return (hit.bucket & (1u << 16)) != 0u;
  }

struct rayQuerySw {
  Ray       ray;
  float     tMin;
  HitResult closest;
  };

void rayQueryInitializeSw(out rayQuerySw rq, vec3 origin, float tMin, vec3 dir, float tMax) {
  rq.ray.origin = origin;
  rq.ray.dir    = dir;
  rq.ray.invDir = 1.0 / dir;
  rq.ray.oriDir = -(origin * rq.ray.invDir);
  rq.tMin       = tMin;
  rq.closest    = HitResult(tMax, vec2(0), BVH_NullNode, 0u);
  }

uvec2 bvhIntersectBox(const Ray ray, const BVHNode n, const float tMax) {
  const vec4 lmin = n.lmin, lmax = n.lmax;
  const vec4 rmin = n.rmin, rmax = n.rmax;

  float dist1 = rayBoxTest(ray, lmin.xyz, lmax.xyz, tMax);
  float dist2 = rayBoxTest(ray, rmin.xyz, rmax.xyz, tMax);
  uint  left  = dist1 != TMax ? floatBitsToUint(lmin.w) : BVH_NullNode;
  uint  right = dist2 != TMax ? floatBitsToUint(lmax.w) : BVH_NullNode;

  if(dist1 > dist2)
    return uvec2(right, left);
  return uvec2(left, right);
  }

void hitAttributes(HitResult hit, vec3 dir, out vec3 normal, out vec2 uv) {
  const BVHNode n      = topLevelAS.node[hit.primitive & 0x0FFFFFFFu];
  const bool    second = bvhGetNodeType(hit.primitive) == BVH_Tri2Node;
  const vec4    e1     = second ? n.rmin : n.lmax;
  const vec4    e2     = second ? n.rmax : n.rmin;
  // Match the winding used by the one-sided rayTriangleTest.
  normal = normalize(cross(e2.xyz, e1.xyz));
  const bool back = bvhGetNodeType(hit.primitive) == BVH_Tri2SidedNode && dot(normal, dir) > 0.0;
  if(back)
    normal = -normal;

  const uvec3 packedUv = floatBitsToUint(back ? n.rmax.xyz : vec3(n.lmin.w, e1.w, e2.w));
  const vec2 a = unpackHalf2x16(packedUv.x);
  const vec2 b = unpackHalf2x16(packedUv.y);
  const vec2 c = unpackHalf2x16(packedUv.z);
  uv = a + hit.bc.x * (b - a) + hit.bc.y * (c - a);
  }

void considerHit(inout HitResult closest, HitResult hit, vec3 dir, float tMin) {
  if(hit.t < tMin || hit.t >= closest.t)
    return;
  if(!hitIsOpaque(hit)) {
    vec3 normal;
    vec2 uv;
    hitAttributes(hit, dir, normal, uv);
    if(sampleHitTexture(hitBucketId(hit), uv, 0.0).a <= 0.5)
      return;
    }
  closest = hit;
  }

uint stack[64];
void rayQueryProceedAlphaTest(inout rayQuerySw rq) {
  const Ray ray = rq.ray;
  HitResult closest = rq.closest;

  uint stackPtr = 0;
  uint bucketId = 0;

  uint node = 0 | BVH_BoxNode;
  while(true) {
    const uint    type = bvhGetNodeType(node);
    const BVHNode n    = topLevelAS.node[node & 0x0FFFFFFF];

    // frequent node types first
    if(type==BVH_BoxNode) {
      const uvec2 ret = bvhIntersectBox(ray, n, closest.t);
      if(ret.y!=BVH_NullNode)
        stack[stackPtr++] = ret.y;
      if(ret.x!=BVH_NullNode) {
        node = ret.x;
        continue;
        }
      }
    else if(type==BVH_Tri2Node) {
      const uint index = node & 0x0FFFFFFFu;
      const vec3 first = rayTriangleTest(ray, n.lmin.xyz, n.lmax.xyz, n.rmin.xyz);
      considerHit(closest, HitResult(first.x, first.yz, BVH_Tri1Node | index, bucketId), ray.dir, rq.tMin);

      const vec3 second = rayTriangleTest(ray, n.lmin.xyz, n.rmin.xyz, n.rmax.xyz);
      considerHit(closest, HitResult(second.x, second.yz, node, bucketId), ray.dir, rq.tMin);
      }
    else if(type==BVH_Tri1Node) {
      const vec3 hit = rayTriangleTest(ray, n.lmin.xyz, n.lmax.xyz, n.rmin.xyz);
      considerHit(closest, HitResult(hit.x, hit.yz, node, bucketId), ray.dir, rq.tMin);
      }
    else if(type==BVH_Tri2SidedNode) {
      const vec3 hit = rayTriangleTest(ray, n.lmin.xyz, n.lmax.xyz, n.rmin.xyz);
      considerHit(closest, HitResult(hit.x, hit.yz, node, bucketId), ray.dir, rq.tMin);
      }
    else if(type==BVH_ObjNode) {
      node     = floatBitsToUint(n.lmin.w);
      bucketId = floatBitsToUint(n.lmax.w);
      continue;
      }

    if(stackPtr == 0)
      break;
    node = stack[--stackPtr];
    }

  rq.closest = closest;
  }

#endif
