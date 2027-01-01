// slug_hdr.h's kFragment for XX's presenter: the finished picture (as large as the window) and the menu's layer over it
// (straight colour times alpha), as HDR10. Compiled to hdr_shaders.h by scripts/hdrshader.py.
cbuffer C : register(b0) { float4 look; float4 curve; };  // paper white, the picture's own, peak, gamma; elbow, offset, 1: stronger colours, 1: a menu
Texture2D<float4> picture : register(t0);
Texture2D<float4> menu : register(t1);
static const float3 r2020 = float3(0.6274040, 0.3292820, 0.0433136), g2020 = float3(0.0690970, 0.9195400, 0.0113612), b2020 = float3(0.0163916, 0.0880132, 0.8955950);
static const float3 gWide = float3(0.0457456, 0.941777, 0.0124772), bWide = float3(-0.00121055, 0.0176041, 0.983607);
static const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
float4 vs(uint id : SV_VertexID) : SV_Position { return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1); }
float3 to2020(float3 c) { return float3(dot(c, r2020), dot(c, g2020), dot(c, b2020)); }
float3 toWide(float3 c) { return float3(dot(c, r2020), dot(c, gWide), dot(c, bWide)); }
float3 pq(float3 nits) {
  float3 y = pow(max(nits, 0) / 10000, m1);
  return pow((c1 + c2 * y) / (1 + c3 * y), m2);
}
float3 plain(float3 c) { return to2020(pow(saturate(c), 2.2)) * look.x; }
float3 game(float3 c) {
  float3 lin = pow(saturate(c), look.w);
  float luma = dot(lin, float3(0.2126, 0.7152, 0.0722));
  float s = saturate((luma - 0.35) / 0.65); // (subtle)
  lin *= curve.x < 0.0 ? 1.0 + (-curve.x - 1.0) * s * s : luma > 0.5 ? (curve.y + luma * curve.x / (curve.x - luma)) / luma : 1 / (1 - luma);
  float3 nits = max(curve.z > 0 ? toWide(lin) : to2020(lin), 0) * look.y;
  float most = max(nits.r, max(nits.g, nits.b));
  return most > look.z ? nits * (look.z / most) : nits;
}
float4 ps(float4 at : SV_Position) : SV_Target {
  float3 nits = game(picture.Load(int3(at.xy, 0)).rgb);
  if (curve.w > 0) {
    float4 c = menu.Load(int3(at.xy, 0));
    if (c.a > 0) {
      float3 above = plain(c.rgb / c.a);
      nits = c.a >= 1 ? above : pow(lerp(pow(max(nits, 0), 1 / 2.2), pow(max(above, 0), 1 / 2.2), c.a), 2.2);
    }
  }
  return float4(pq(nits), 1);
}
