#version 450

#include "scene.glsl"

layout(location = 0) out flat uint  axis;
layout(location = 1) out flat float scale;
layout(location = 2) out flat vec4  baseColor;

layout(std140, push_constant) uniform Push {
  vec3 origin;
  };

layout(binding = 0, std140) uniform UboScene {
  SceneDesc scene;
  };

const vec3 v[8] = {
  {-1,-1,-1},
  { 1,-1,-1},
  { 1, 1,-1},
  {-1, 1,-1},

  {-1,-1, 1},
  { 1,-1, 1},
  { 1, 1, 1},
  {-1, 1, 1},
  };

const uint index[36] = {
  0, 1, 3, 3, 1, 2,
  1, 5, 2, 2, 5, 6,
  5, 4, 6, 6, 4, 7,
  4, 0, 7, 7, 0, 3,
  3, 2, 7, 7, 2, 6,
  4, 5, 0, 0, 5, 1
  };

const vec4 axisColor[3] = {
  {1.00, 0.02, 0.02, 1.0},
  {0.02, 1.00, 0.02, 1.0},
  {0.02, 0.02, 1.00, 1.0},
  };

void main() {
  const vec3 vert = v[index[gl_VertexIndex]];

  scale = (scene.viewProject * vec4(origin, 1.0)).w/1000.0;

  vec3  size  = vec3(200,10,10) * scale;
  vec3  pos   = vert * size;
  pos.x = max(pos.x, 10 * scale);

  baseColor = vec4(1);
  if(gl_InstanceIndex==0) {
    pos       = pos.xyz;
    axis      = 0;
    baseColor = axisColor[0];
    }
  else if(gl_InstanceIndex==1) {
    pos       = pos.yxz;
    axis      = 1;
    baseColor = axisColor[1];
    }
  else if(gl_InstanceIndex==2) {
    pos       = pos.yzx;
    axis      = 2;
    baseColor = axisColor[2];
    }
  else if(gl_InstanceIndex==3) {
    pos       = vert * vec3(10) * scale;
    axis      = 3;
    baseColor = vec4(1);
    }
  else if(gl_InstanceIndex<7) {
    const uint plane  = gl_InstanceIndex - 4;
    const uint normal = (plane + 2) % 3;

    pos = vec3(0);
    pos[plane]           = (vert.x + 1) * 50 * scale;
    pos[(plane + 1) % 3] = (vert.y + 1) * 50 * scale;

    pos[normal] = vert.z * scale;
    axis        = gl_InstanceIndex;
    baseColor   = vec4(1.0, 0.6, 0.08, 0.25);
    }
  else {
    const uint normal = gl_InstanceIndex - 7;
    vec3 extent    = vec3(200);
    extent[normal] = 5;
    pos            = vert * extent * scale;
    axis           = gl_InstanceIndex;
    baseColor      = axisColor[normal];
    }
  gl_Position = scene.viewProject * vec4(origin + pos, 1.0);
  }
