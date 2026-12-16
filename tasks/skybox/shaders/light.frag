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
void main()
{
  float z = texture(depthTex, uv).r;
  vec3 p = world(uv, z);
  vec3 n = decode(texture(normals, uv).rg);
  vec3 color = z == 1. ? textureLod(sky, normalize(p - u.eye.xyz), 0.).rgb
                       : shade(p, n, texture(base, uv).rgb, texture(material, uv).rgb, 1.);
  result = vec4(pow(color, vec3(1. / 2.2)), 1);
}
