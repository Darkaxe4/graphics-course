#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#define READ_EXPOSURE
#include "meter.glsl"
layout(binding = 13) uniform sampler3D grade;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main()
{
  vec3 c = texture(hdr, uv).rgb;
  if (u.post.x > .5)
  {
    c *= meter.exposure;
    c = clamp(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0., 1.);
  }
  c = clamp(c, 0., 1.);
  c = mix(12.92 * c, 1.055 * pow(c, vec3(1. / 2.4)) - .055, greaterThan(c, vec3(.0031308)));
  if (u.post.y > .5)
    c = texture(grade, c).rgb;
  if (u.post.w > .5)
    c = mix(c / 12.92, pow((c + .055) / 1.055, vec3(2.4)), greaterThan(c, vec3(.04045)));
  result = vec4(c, 1);
}
