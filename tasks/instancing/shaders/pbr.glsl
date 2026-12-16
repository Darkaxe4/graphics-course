vec3 shade(vec3 p, vec3 n, vec3 color, vec3 arm, float visibility)
{
  vec3 l = normalize(u.sun.xyz), v = normalize(u.eye.xyz - p), h = normalize(v + l);
  float nl = max(dot(n, l), 0.), nv = max(dot(n, v), .001), nh = max(dot(n, h), 0.);
  float a2 = pow(max(.08, arm.y), 4.);
  float f = nh * nh * (a2 - 1.) + 1.;
  float D = a2 / (3.141593 * f * f);
  float k = pow(arm.y + 1., 2.) / 8.;
  float G = nl * nv / (mix(nl, 1., k) * mix(nv, 1., k));
  vec3 F0 = mix(vec3(.04), color, arm.z);
  vec3 F = F0 + (1. - F0) * pow(1. - clamp(dot(h, v), 0., 1.), 5.);
  vec3 brdf = (1. - F) * (1. - arm.z) * color / 3.141593 + D * F * G / max(.001, 4. * nl * nv);
  return color * vec3(.17, .21, .28) * arm.x + brdf * nl * vec3(1., .92, .8) * u.sun.w * visibility;
}
