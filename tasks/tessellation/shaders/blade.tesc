#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
layout(vertices = 3) out;
layout(location = 0) in vec3 normals[];
layout(location = 1) in vec3 colors[];
layout(location = 2) in float phases[];
layout(location = 0) out vec3 n[];
layout(location = 1) out vec3 color[];
layout(location = 2) out float phase[];
void main()
{
  gl_out[gl_InvocationID].gl_Position = gl_in[gl_InvocationID].gl_Position;
  n[gl_InvocationID] = normals[gl_InvocationID];
  color[gl_InvocationID] = colors[gl_InvocationID];
  phase[gl_InvocationID] = phases[gl_InvocationID];
  if (gl_InvocationID == 0)
  {
    float d = distance(gl_in[0].gl_Position.xyz, u.eye.xyz);
    float t = smoothstep(min(u.wind.w, u.grass.z - .1), u.grass.z, d);
    float level = mix(max(1., round(u.grass.w)), 1., t);
    gl_TessLevelOuter[0] = gl_TessLevelOuter[1] = level;
    gl_TessLevelOuter[2] = 1.;
    gl_TessLevelInner[0] = level;
  }
}
