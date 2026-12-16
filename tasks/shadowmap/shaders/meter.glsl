layout(binding = 11) uniform sampler2D hdr;
#ifdef READ_EXPOSURE
layout(std430, binding = 12) readonly buffer Meter
#else
layout(std430, binding = 12) buffer Meter
#endif
{
  uint lo, hi, bins[100];
  float exposure;
}
meter;
float luminance(ivec2 p)
{
  return max(.0001, dot(texelFetch(hdr, p, 0).rgb, vec3(.2126, .7152, .0722)));
}
vec2 rangeEV()
{
  float lo = log2(uintBitsToFloat(meter.lo));
  return vec2(lo, max(lo + .001, log2(uintBitsToFloat(meter.hi))));
}
