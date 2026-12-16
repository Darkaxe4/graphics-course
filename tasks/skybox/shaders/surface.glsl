#include "encoding.glsl"
layout(location = 0) out vec4 base;
layout(location = 1) out vec4 packedN;
layout(location = 2) out vec4 material;
void surface(vec3 pos, vec3 n, vec3 albedo, vec3 arm)
{
  base = vec4(albedo, 1);
  packedN = vec4(encode(n), 0, 1);
  material = vec4(arm, 1);
}
