#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "surface.glsl"
layout(location = 0) in vec3 p;
layout(location = 1) in vec3 n;
layout(location = 2) in vec3 color;
void main()
{
  surface(p, normalize(n), color, vec3(.9, .76, 0));
}
