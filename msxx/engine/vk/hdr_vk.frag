#version 450
#extension GL_EXT_samplerless_texture_functions : require
// ../hdr/hdr.hlsl for Vulkan, line for line: the finished picture (as large as the window) and the menu's layer over it
// (straight colour times alpha), as HDR10. Compiled to hdr_spirv.h by glsl.sh (the glslang that is in thirdparty).
layout(push_constant) uniform C { vec4 look; vec4 curve; };  // paper white, the picture's own, peak, gamma; elbow, offset, 1: stronger colours, 1: a menu
layout(set = 0, binding = 0) uniform texture2D picture;
layout(set = 1, binding = 0) uniform texture2D menu;
layout(location = 0) out vec4 colour;
const vec3 r2020 = vec3(0.6274040, 0.3292820, 0.0433136), g2020 = vec3(0.0690970, 0.9195400, 0.0113612), b2020 = vec3(0.0163916, 0.0880132, 0.8955950);
const vec3 gWide = vec3(0.0457456, 0.941777, 0.0124772), bWide = vec3(-0.00121055, 0.0176041, 0.983607);
const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
vec3 to2020(vec3 c) { return vec3(dot(c, r2020), dot(c, g2020), dot(c, b2020)); }
vec3 toWide(vec3 c) { return vec3(dot(c, r2020), dot(c, gWide), dot(c, bWide)); }
vec3 pq(vec3 nits) {
  vec3 y = pow(max(nits, vec3(0)) / 10000, vec3(m1));
  return pow((c1 + c2 * y) / (1 + c3 * y), vec3(m2));
}
vec3 plain(vec3 c) { return to2020(pow(clamp(c, 0, 1), vec3(2.2))) * look.x; }
vec3 game(vec3 c) {
  vec3 lin = pow(clamp(c, 0, 1), vec3(look.w));
  float luma = dot(lin, vec3(0.2126, 0.7152, 0.0722));
  float s = clamp((luma - 0.35) / 0.65, 0, 1); // (subtle)
  lin *= curve.x < 0.0 ? 1.0 + (-curve.x - 1.0) * s * s : luma > 0.5 ? (curve.y + luma * curve.x / (curve.x - luma)) / luma : 1 / (1 - luma);
  vec3 nits = max(curve.z > 0 ? toWide(lin) : to2020(lin), vec3(0)) * look.y;
  float most = max(nits.r, max(nits.g, nits.b));
  return most > look.z ? nits * (look.z / most) : nits;
}
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec3 nits = game(texelFetch(picture, at, 0).rgb);
  if (curve.w > 0) {
    vec4 c = texelFetch(menu, at, 0);
    if (c.a > 0) {
      vec3 above = plain(c.rgb / c.a);
      nits = c.a >= 1 ? above : pow(mix(pow(max(nits, vec3(0)), vec3(1 / 2.2)), pow(max(above, vec3(0)), vec3(1 / 2.2)), c.a), vec3(2.2));
    }
  }
  colour = vec4(pq(nits), 1);
}
