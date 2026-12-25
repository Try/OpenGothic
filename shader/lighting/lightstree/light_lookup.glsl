#ifndef LIGHTSTREE_LIGHT_LOOKUP_GLSL
#define LIGHTSTREE_LIGHT_LOOKUP_GLSL

vec3 traverseLightTree(vec3 wpos, vec3 norm) {
  uint stack[32];
  uint ptr  = 0u;
  uint node = BVH_BoxNode;
  vec3 ret  = vec3(0);
  while(node!=BVH_NullNode) {
    const BVHNode n = bvhData.node[node & 0x0FFFFFFFu];
    if(bvhGetNodeType(node)==BVH_LightNode) {
      const vec3  delta = wpos - n.lmin;
      const float dist  = length(delta);
      if(dist>0.0)
        ret += lightIntensity(norm, dist, delta/dist, uintBitsToFloat(n.ptrL)) * n.lmax;
      } else {
      const bool left  = bvhIntersectBox(wpos, n.lmin, n.lmax);
      const bool right = bvhIntersectBox(wpos, n.rmin, n.rmax);
      if(left || right) {
        if(left && right && ptr<stack.length())
          stack[ptr++] = n.ptrR;
        node = left ? n.ptrL : n.ptrR;
        continue;
        }
      }
    if(ptr==0u)
      break;
    node = stack[--ptr];
    }
  return ret;
  }

#endif
