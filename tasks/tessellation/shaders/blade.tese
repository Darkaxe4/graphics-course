#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "blade.glsl"
layout(triangles, fractional_odd_spacing, ccw) in;
layout(location = 0) in vec3 normals[];
layout(location = 1) in vec3 colors[];
layout(location = 2) in float phases[];
layout(location = 0) out vec3 n;
layout(location = 1) out vec3 color;
void main()
{
  vec3 b = gl_TessCoord;
  vec3 p = b.x * gl_in[0].gl_Position.xyz + b.y * gl_in[1].gl_Position.xyz +
    b.z * gl_in[2].gl_Position.xyz;
  n = normals[0];
  color = b.x * colors[0] + b.y * colors[1] + b.z * colors[2];
  gl_Position = u.vp * vec4(bend(p, b.z, phases[0]), 1.);
}
