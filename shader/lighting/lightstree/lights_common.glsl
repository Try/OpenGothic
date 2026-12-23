#ifndef LIGHTSTREE_COMMON_GLSL
#define LIGHTSTREE_COMMON_GLSL

#include "common.glsl"

const uint BVH_NullNode  = 0x00000000;
const uint BVH_BoxNode   = 0x10000000;
const uint BVH_LightNode = 0x50000000;

struct PTreeNode {
#ifdef PT_REFERENCE
  vec3  centerL; float weightL;
  uvec3 padd0;   uint  ptrL;
  vec3  centerR; float weightR;
  uvec3 padd1;   uint  ptrR;
#else
  // Store the bounds of the light positions in the reference node's padding.
  vec3  centerL; float weightL;
  uvec3 boundsL; uint  ptrL;
  vec3  centerR; float weightR;
  uvec3 boundsR; uint  ptrR;
#endif
  };

struct BVHNode {
  vec3 lmin; uint padd0;
  vec3 lmax; uint ptrL;
  vec3 rmin; uint padd1;
  vec3 rmax; uint ptrR;
  };

uint bvhGetNodeType(uint ptr) {
  return ptr & 0xF0000000;
  }

bool bvhIntersectBox(vec3 point, vec3 lo, vec3 hi){
  return all(lessThanEqual(lo, point)) && all(lessThanEqual(point, hi));
  }

float grayscale(vec3 color) {
  return dot(color, vec3(0.2125, 0.7154, 0.0721));
  }

float bvhLightsNodeWeight(const vec3 wpos, const vec3 norm, const vec3 cen, float wFlux) {
  vec3  dlen                = wpos - cen;
  float distSq              = max(dot(dlen, dlen), 0.0001f);
  float distanceAttenuation = 1.0 / distSq;
  return distanceAttenuation * wFlux;
  }

struct LightBounds{
  vec3 lo;
  vec3 hi;
};

// Store min/max offsets in units of 8 cm to keep large groups within FP16 range.
uvec3 packLightBounds(vec3 center, vec3 lo, vec3 hi) {
  lo = (lo - center) / 8.0;
  hi = (hi - center) / 8.0;
  return uvec3(packHalf2x16(vec2(lo.x, hi.x)),
               packHalf2x16(vec2(lo.y, hi.y)),
               packHalf2x16(vec2(lo.z, hi.z)));
  }

LightBounds unpackLightBounds(vec3 center, uvec3 bounds) {
  vec2 x = unpackHalf2x16(bounds.x);
  vec2 y = unpackHalf2x16(bounds.y);
  vec2 z = unpackHalf2x16(bounds.z);
  // Expand slightly to compensate for FP16 rounding.
  LightBounds lb;
  lb.lo = center + vec3(x.x, y.x, z.x) * 8.01;
  lb.hi = center + vec3(x.y, y.y, z.y) * 8.01;
  return lb;
  }

float bvhLightsNodeWeight(const vec3 wpos, const vec3 norm, const vec3 cen, float wFlux, uvec3 bounds) {
  LightBounds lb;
  lb = unpackLightBounds(cen - wpos, bounds);
  vec3 corner = mix(lb.lo, lb.hi, greaterThan(norm, vec3(0)));
  if(dot(norm, corner) <= 0.0)
    return 0.0;

  vec3 gap = max(max(lb.lo, -lb.hi), vec3(0));
  return wFlux / (dot(gap, gap) + 150.0 * 150.0);
  }

float squareFalloffAttenuation(const float distance, const float lightInvRadius) {
  float distanceSquare = (distance * distance);
  float factor         = distanceSquare * lightInvRadius * lightInvRadius;
  float smoothFactor   = max(1.0 - factor * factor, 0.0);
  return (smoothFactor * smoothFactor) / max(factor, 0.005);
  }

//FIXME: copypaste of RTSM; duplicate if lights.frag logic
float lightIntensity(const vec3 normal, const float distance, const vec3 ldir, const float lightRange) {
  if(distance>lightRange)
    return 0;

  float falloff = squareFalloffAttenuation(distance, 1.0/lightRange);
  float lambert = max(0.0,-dot(ldir,normal));

  return lambert * falloff * 0.25;
  }

#endif
