#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
struct Instance
{
  mat4 model;
  vec4 tint;
};
layout(std430, binding = 3) readonly buffer Rocks
{
  Instance rocks[];
};
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 0) out vec3 p;
layout(location = 1) out vec3 n;
layout(location = 2) out vec3 color;
void main()
{
  Instance r = rocks[gl_InstanceIndex];
  p = (r.model * vec4(position, 1)).xyz;
  n = normalize(mat3(r.model) * normal);
  color = r.tint.rgb;
  gl_Position = u.vp * vec4(p, 1);
}
