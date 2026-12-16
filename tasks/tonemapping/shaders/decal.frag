#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "world.glsl"
#include "surface.glsl"
layout(location = 0) in vec2 uv;
void main()
{
  float z = texture(depthTex, uv).r;
  vec3 p = world(uv, z);
  vec3 centers[3] = vec3[](vec3(0, 14, 32), vec3(-9, 12, 39), vec3(14, 11, 45));
  vec3 q = vec3(2);
  for (int i = 0; i < 3; i++)
  {
    vec3 local = (p - centers[i]) / vec3(4, 17, 5);
    if (all(lessThanEqual(abs(local), vec3(1))))
      q = local;
  }
  if (z >= 1. || length(q.xz) >= 1.)
    discard;
  vec3 tc = vec3(q.xz * .5 + .5, 4);
  vec4 m = textureLod(biomes, tc, 1.);
  tc.z++;
  vec2 slope = vec2(
                 textureLodOffset(biomes, tc, 1., ivec2(1, 0)).r,
                 textureLodOffset(biomes, tc, 1., ivec2(0, 1)).r) -
    textureLod(biomes, tc, 1.).r;
  float a = (1. - smoothstep(.48, 1., length(q.xz))) * u.detail.z;
  surface(p, normalize(vec3(-slope.x, .15, -slope.y)), pow(m.rgb, vec3(2.2)), vec3(1, m.a, 0));
  base.a = a;
  packedN.a = material.a = a * u.detail.w;
}
