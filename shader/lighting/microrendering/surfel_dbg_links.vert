#version 450

#extension GL_GOOGLE_include_directive : enable

#include "microrendering.glsl"

const vec2 quad[6] = vec2[6](vec2(0,-1), vec2(1,-1), vec2(1,1),
                              vec2(0,-1), vec2(1,1), vec2(0,1));

layout(binding = 0, std140) uniform UboScene { SceneDesc scene; };
layout(binding = 5, std430) readonly buffer b5 { SurfelArrayHeader surfelHeader; surfel surfels[]; };

layout(location = 0) flat out vec3 color;
layout(location = 1) out float lineDistance;

void main() {
  gl_Position = vec4(0, 0, -1, 1);
  color = vec3(1);
  lineDistance = 0.0;
  const uint selected = surfelHeader.selected;
  if(selected == NULL)
    return;

  const vec3 pos = surfels[selected].pos;
  const vec4 a = scene.viewProject * vec4(pos, 1.0);
  const vec2 uv = quad[gl_VertexIndex];
  if(gl_InstanceIndex == 16) {
    const vec2 marker = vec2(uv.x * 2.0 - 1.0, uv.y);
    gl_Position = vec4(a.xy / a.w + marker * 3.0 * scene.screenResInv, 0, 1);
    return;
    }

  // Draw the retained cage last when both levels share a corner.
  const uint links = surfelHeader.dbgLinks;
  const int i = (links & 0xAAAA0000u) == 0u ? (gl_InstanceIndex ^ 8) : gl_InstanceIndex;
  const uint code = (links >> (2 * i)) & 3u;
  if(code == 0u)
    return;

  probeQuery cage;
  const int lod = int(surfelHeader.dbgLod) - i / 8;
  probeQueryInitialize(cage, receiverPosition(pos, surfels[selected].normal, lod), lod);
  probeQueryProceed(cage, i % 8);
  vec4 b = scene.viewProject * vec4(probeQueryWorldPos(cage), 1.0);
  if(b.z < 0.0)
    b = mix(a, b, a.z / (a.z - b.z));

  const vec2 start = a.xy / a.w;
  const vec2 end = b.xy / b.w;
  const vec2 dir = (end - start) * vec2(scene.screenRes);
  color = code == 1u ? vec3(0, 0.15, 1) : (code == 2u ? vec3(1, 0, 0) : vec3(0, 1, 0));
  if(dot(dir, dir) < 4.0) {
    // A surfel can coincide with a probe. Leave a colored border around the pick marker.
    const vec2 marker = vec2(uv.x * 2.0 - 1.0, uv.y);
    gl_Position = vec4(start + marker * 5.0 * scene.screenResInv, 0, 1);
    return;
    }
  const vec2 side = normalize(vec2(-dir.y, dir.x));
  lineDistance = uv.x * length(dir) * 0.5;
  const float depth = mix(a.z / a.w, b.z / b.w, uv.x);
  gl_Position = vec4(mix(start, end, uv.x) + side * uv.y * 3.0 * scene.screenResInv, depth, 1);
  }
