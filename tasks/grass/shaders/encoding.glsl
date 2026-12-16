vec2 sign2(vec2 v)
{
  return mix(vec2(-1), vec2(1), greaterThanEqual(v, vec2(0)));
}
vec2 encode(vec3 n)
{
  n /= dot(abs(n), vec3(1));
  return .5 + .5 * (n.z < 0. ? (1. - abs(n.yx)) * sign2(n.xy) : n.xy);
}
vec3 decode(vec2 f)
{
  f = f * 2. - 1.;
  vec3 n = vec3(f, 1. - abs(f.x) - abs(f.y));
  if (n.z < 0.)
    n.xy = (1. - abs(n.yx)) * sign2(n.xy);
  return normalize(n);
}
