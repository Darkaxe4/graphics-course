#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "blade.glsl"
layout(location = 0) out vec3 n;
layout(location = 1) out vec3 color;
layout(location = 2) out float phase;
void main()
{
  Blade b = blades[gl_InstanceIndex];
  float t = float(gl_VertexIndex / 2);
  float a = b.shape.y;
  vec3 side = vec3(cos(a), 0, sin(a));
  vec3 p = b.rootHeight.xyz + vec3(0, b.rootHeight.w * t, 0) +
    side * (float(gl_VertexIndex % 2) * 2. - 1.) * (1. - t) * b.shape.x;
  n = normalize(vec3(-side.z, 1., side.x));
  color = mix(vec3(.028, .075, .009), vec3(.29, .49, .063), t) * b.shape.z;
  gl_Position = vec4(p, 1.);
  phase = b.shape.w;
}
