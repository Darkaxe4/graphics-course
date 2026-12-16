layout(binding = 4) uniform sampler2D depthTex;
vec3 world(vec2 uv, float z)
{
  vec4 p = u.inv * vec4(uv * 2. - 1., z, 1);
  return p.xyz / p.w;
}
