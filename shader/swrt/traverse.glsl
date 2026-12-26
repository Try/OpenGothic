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

struct rayQuerySw {
  Ray       ray;
  float     tMin;
  HitResult closest;
  };

void rayQueryInitializeSw(out rayQuerySw rq, vec3 origin, float tMin, vec3 dir, float tMax) {
  rq.ray.origin = origin;
  rq.ray.dir    = dir;
  // Grid-aligned rays need finite reciprocals for the box test's fused multiply-add.
  rq.ray.invDir = 1.0 / mix(dir, vec3(1e-20), equal(dir, vec3(0.0)));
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

vec2 triangleUv(uint uv0, uint uv1, uint uv2, vec2 bc) {
  const vec2 a = unpackHalf2x16(uv0);
  const vec2 b = unpackHalf2x16(uv1);
  const vec2 c = unpackHalf2x16(uv2);
  return a + bc.x * (b - a) + bc.y * (c - a);
  }

void hitAttributes(HitResult hit, out vec3 normal, out vec2 uv) {
  const uvec3 slots = triangleSlots(hit.packet, hit.primitive);
  const uvec4 e1    = topLevelAS.data[slots.y];
  const uvec4 e2    = topLevelAS.data[slots.z];

  normal = normalize(cross(uintBitsToFloat(e2.xyz), uintBitsToFloat(e1.xyz)));
  uv     = triangleUv(topLevelAS.data[slots.x].w, e1.w, e2.w, hit.bc);
  }

void intersectTriangle(const Ray ray, float tMin, uint packet, uint word, inout HitResult closest) {
  const uint bucket = topLevelAS.data[packet].y;
  const uint flags  = bucket >> 16;
  if((flags & BK_WATER) != 0u)
    return;

  const uint  triangle = topLevelAS.data[packet + (word >> 2u)][word & 3u];
  const uvec3 slots    = triangleSlots(packet, triangle);
  const uvec4 o        = topLevelAS.data[slots.x];
  const uvec4 e1       = topLevelAS.data[slots.y];
  const uvec4 e2       = topLevelAS.data[slots.z];

  // Alpha-tested foliage can be open geometry. Keep solid backfaces for probe classification.
  const bool alphaTest = (flags & BK_SOLID) == 0u;
  const bool cull      = alphaTest || (triangle & BVH_CullBackface) != 0u;
  const vec3 hit       = rayTriangleTest(ray, uintBitsToFloat(o.xyz), uintBitsToFloat(e1.xyz),
                                         uintBitsToFloat(e2.xyz), cull);
  if(hit.x < tMin || hit.x >= closest.t)
    return;

  if(alphaTest) {
    const vec2 uv = triangleUv(o.w, e1.w, e2.w, hit.yz);
    if(sampleHitTexture(bucket & 0xFFFFu, uv, 0.0).a <= 0.5)
      return;
    }
  closest = HitResult(hit.x, hit.yz, triangle, packet);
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
      const uint word  = index & 255u;
      const uint count = index >> 8u;
      intersectTriangle(ray, rq.tMin, packet, word, closest);
      if(count > 1u) {
        node = BVH_Tri1Node | ((count - 1u) << 8u) | (word + 1u);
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
