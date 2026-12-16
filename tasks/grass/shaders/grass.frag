#version 450
#extension GL_GOOGLE_include_directive : require
#include "surface.glsl"
layout(location = 0) in vec3 n;
layout(location = 1) in vec3 color;
void main()
{
  surface(vec3(0), normalize(n), color, vec3(.85, .76, 0));
}
