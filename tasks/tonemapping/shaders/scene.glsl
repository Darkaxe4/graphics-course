layout(std430, binding = 0) readonly buffer Scene
{
  vec4 rock;
  mat4 vp, inv;
  vec4 eye, sun, detail;
  vec4 cloud, layer;
  vec4 post;
}
u;
layout(binding = 1) uniform sampler2D terrain;
layout(binding = 2) uniform sampler2DArray biomes;
float elevation(vec2 p)
{
  return textureLod(terrain, p / 200. + .5, 0).r;
}
