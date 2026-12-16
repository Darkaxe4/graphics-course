#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "world.glsl"
#include "encoding.glsl"
#include "pbr.glsl"
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
layout(binding = 5) uniform sampler2D base;
layout(binding = 6) uniform sampler2D normals;
layout(binding = 7) uniform sampler2D material;
layout(binding = 8) uniform samplerCube sky;
layout(binding = 14) uniform sampler2D shadowMap;

float visibility(vec3 p)
{
  vec4 q = u.light * vec4(p, 1);
  vec3 s = q.xyz / q.w;
  s.xy = s.xy * .5 + .5;
  ivec2 size = textureSize(shadowMap, 0);
  vec2 texel = s.xy * vec2(size) - .5;

  // Recover the geometric receiver plane before any divergent branches.
  // Its depth gradient is expressed in shadow-map texels.
  vec3 receiver = vec3(texel, s.z);
  vec3 plane = cross(dFdx(receiver), dFdy(receiver));
  vec2 gradient = abs(plane.z) > 1e-8 ? -plane.xy / plane.z : vec2(0);
  if (any(lessThan(s, vec3(0))) || any(greaterThan(s, vec3(1))))
    return 1.;

  // Limit extrapolation at silhouettes and near grazing angles.
  gradient = clamp(gradient, vec2(-.0015), vec2(.0015));
  float bias = .000035 + .15 * length(gradient);
  ivec2 center = ivec2(floor(texel + .5));
  float sum = 0.;
  float weightSum = 0.;
  for (int y = -2; y <= 2; ++y)
    for (int x = -2; x <= 2; ++x)
    {
      ivec2 tap = clamp(center + ivec2(x, y), ivec2(0), size - 1);
      vec2 delta = vec2(tap) - texel;
      float reference = s.z + dot(gradient, delta) - bias;
      // The outer weight goes to zero when the 5x5 footprint moves by one texel.
      vec2 w = max(vec2(2.5) - abs(delta), vec2(0));
      float weight = w.x * w.y;
      sum += weight * float(reference <= texelFetch(shadowMap, tap, 0).r);
      weightSum += weight;
    }
  return sum / weightSum;
}

void main()
{
  float z = texture(depthTex, uv).r;
  vec3 p = world(uv, z);
  float sunlight = visibility(p);
  vec3 n = decode(texture(normals, uv).rg);
  vec3 color = z == 1.
    ? textureLod(sky, normalize(p - u.eye.xyz), 0.).rgb
    : shade(p, n, texture(base, uv).rgb, texture(material, uv).rgb, sunlight);
  result = vec4(color, 1);
}
