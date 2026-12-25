#ifndef SWRT_TRAVERSE_GLSL
#define SWRT_TRAVERSE_GLSL

struct HitResult {
  float t;
  vec2  bc;
  uint  primitive;
  uint  packet;
  };

uint hitBucketId(HitResult hit) {
  return topLevelAS.data[hit.packet].y & 0xFFFFu;
  }

bool hitIsOpaque(HitResult hit) {
  return (topLevelAS.data[hit.packet].y & (1u << 16)) != 0u;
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

// Keep the CPU uint blob bound as std430 uvec4[] for aligned 16-byte box and vector loads.
// Mali Bifrost favors 128-bit transfers. Metal may miss load combining with unsigned
// indices. Intel's block-read gains depend on coherent accesses across lanes.
uvec3 triangleSlots(uint packet, uint triangle) {
  return packet + ((uvec3(triangle) >> uvec3(0, 8, 16)) & 255u);
  }

void hitAttributes(HitResult hit, out vec3 normal, out vec2 uv) {
  const uvec3 slots = triangleSlots(hit.packet, hit.primitive);
  const uvec4 e1    = topLevelAS.data[slots.y];
  const uvec4 e2    = topLevelAS.data[slots.z];

  normal = normalize(cross(uintBitsToFloat(e2.xyz), uintBitsToFloat(e1.xyz)));

  const vec2 a = unpackHalf2x16(topLevelAS.data[slots.x].w);
  const vec2 b = unpackHalf2x16(e1.w);
  const vec2 c = unpackHalf2x16(e2.w);
  uv = a + hit.bc.x * (b - a) + hit.bc.y * (c - a);
  }

void considerHit(inout HitResult closest, HitResult hit, float tMin) {
  if(hit.t < tMin || hit.t >= closest.t)
    return;
  const uint bucket = topLevelAS.data[hit.packet].y;
  const uint flags  = bucket >> 16;

  if(flags==BK_WATER)
    return;

  if((flags&BK_SOLID) == 0) {
    vec3 normal;
    vec2 uv;
    hitAttributes(hit, normal, uv);
    if(sampleHitTexture(bucket & 0xFFFFu, uv, 0.0).a <= 0.5)
      return;
    }
  closest = hit;
  }

void rayQueryProceedAlphaTest(inout rayQuerySw rq) {
  uint stack[64];

  const Ray ray = rq.ray;
  HitResult closest = rq.closest;

  uint stackPtr = 0;
  uint packet   = 0;

  uint node = 0 | BVH_BoxNode;
  while(true) {
    const uint type  = bvhGetNodeType(node);
    const uint index = node & 0x0FFFFFFFu;
    if(type==BVH_BoxNode) {
      const BVHNode n = BVHNode(uintBitsToFloat(topLevelAS.data[index+0u]),
                                uintBitsToFloat(topLevelAS.data[index+1u]),
                                uintBitsToFloat(topLevelAS.data[index+2u]),
                                uintBitsToFloat(topLevelAS.data[index+3u]));
      const uvec2 ret = bvhIntersectBox(ray, n, closest.t);
      if(ret.y!=BVH_NullNode)
        stack[stackPtr++] = ret.y;
      if(ret.x!=BVH_NullNode) {
        node = ret.x;
        continue;
        }
      }
    else if(type==BVH_Tri1Node) {
      // Leaf payload packs the remaining count above an 8-bit packet-relative word offset.
      const uint  word     = index & 255u;
      const uint  triangle = topLevelAS.data[packet + (word >> 2u)][word & 3u];
      const uvec3 slots    = triangleSlots(packet, triangle);

      const vec3 o  = uintBitsToFloat(topLevelAS.data[slots.x].xyz);
      const vec3 e1 = uintBitsToFloat(topLevelAS.data[slots.y].xyz);
      const vec3 e2 = uintBitsToFloat(topLevelAS.data[slots.z].xyz);

      const vec3 hit = rayTriangleTest(ray, o, e1, e2, (triangle & BVH_CullBackface) != 0u);
      considerHit(closest, HitResult(hit.x, hit.yz, triangle, packet), rq.tMin);
      if((index >> 8u) > 1u) {
        node = node - 256u + 1u;
        continue;
        }
      }
    else if(type==BVH_ObjNode) {
      packet = index;
      node   = topLevelAS.data[packet].x;
      continue;
      }

    if(stackPtr == 0)
      break;
    node = stack[--stackPtr];
    }

  rq.closest = closest;
  }

#endif
