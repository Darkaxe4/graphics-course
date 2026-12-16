#include "pbr.glsl"
layout(location = 0) out vec4 result;
void surface(vec3 pos, vec3 n, vec3 albedo, vec3 arm)
{
  result = vec4(pow(shade(pos, n, albedo, arm, 1.), vec3(1. / 2.2)), 1);
}
