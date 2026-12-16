#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
layout(location = 0) out vec3 p;
void main()
{
  vec2 xz = vec2(gl_VertexIndex % 257, gl_VertexIndex / 257) * (200. / 256.) - 100.;
  p = vec3(xz.x, elevation(xz), xz.y);
  gl_Position = u.vp * vec4(p, 1);
}
