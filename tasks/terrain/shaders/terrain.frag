#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "surface.glsl"
layout(location = 0) in vec3 p;
void main()
{
  vec2 x = p.xz;
  vec2 d = vec2(200. / 1024., 0);
  vec2 slope =
    vec2(elevation(x + d) - elevation(x - d), elevation(x + d.yx) - elevation(x - d.yx)) /
    (2. * d.x);
  vec3 t = smoothstep(vec3(.8, 11, 19), vec3(3, 16, 24), vec3(p.y));
  vec4 weights = vec4(1. - t.x, t.x - t.y, t.y - t.z, t.z);
  vec4 mat = vec4(0);
  vec2 uv = x * u.detail.x / 100.;
  for (int i = 0; i < 4; i++)
  {
    mat += weights[i] * texture(biomes, vec3(uv, 2 * i));
    vec3 q = vec3(uv, 2 * i + 1);
    slope += weights[i] * u.detail.y *
      vec2(textureOffset(biomes, q, ivec2(1, 0)).r - textureOffset(biomes, q, ivec2(-1, 0)).r,
           textureOffset(biomes, q, ivec2(0, 1)).r - textureOffset(biomes, q, ivec2(0, -1)).r) *
      5.;
  }
  vec3 albedo = pow(mat.rgb, vec3(2.2));
  albedo = mix(vec3(.025, .19, .23), albedo, smoothstep(-.4, .15, p.y));
  surface(p, normalize(vec3(-slope.x, 1, -slope.y)), albedo, vec3(1, mat.a, 0));
}
