struct Blade
{
  vec4 rootHeight;
  vec4 shape;
};
#ifdef GENERATE_BLADES
layout(std430, binding = 15) buffer Meadow
#else
layout(std430, binding = 15) readonly buffer Meadow
#endif
{
  Blade blades[];
};
vec3 bend(vec3 p, float t, float phase)
{
  float wave = sin(dot(p.xz, vec2(.51, .28)) + u.eye.w * u.wind.z + phase * .6);
  return p + vec3(cos(u.wind.x), 0, sin(u.wind.x)) * u.wind.y * t * t * (.6 + .4 * wave);
}
