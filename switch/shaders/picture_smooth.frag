#version 460
layout(binding = 0) uniform sampler2D u_picture;
layout(std140, binding = 0) uniform Params {
  vec4 rect;  // where the picture is on the screen, in screen pixels: x, y, width, height
  vec4 size;  // the picture: width, height, 1 / width, 1 / height
  vec4 level; // x: brightness (lower while paused)
};
layout(location = 0) out vec4 o_color;

// Edge smoothing after xBR level 2 (Hyllian's "xbr-lv2", MIT licence, Copyright (C) 2011-2015 Hyllian): finds the
// slopes the artist drew as stairs and draws them as straight edges, without blurring the flat parts.
//
//          A1 B1 C1
//       A0  A  B  C C4
//       D0  D  E  F F4
//       G0  G  H  I I4
//          G5 H5 I5
ivec2 cell;
vec3 pick(int x, int y) {
  return texelFetch(u_picture, clamp(cell + ivec2(x, y), ivec2(0), ivec2(size.xy) - 1), 0).rgb;
}
float luma(vec3 c) { return dot(c, vec3(14.352, 28.176, 5.472)); }
vec4 apart(vec4 a, vec4 b) { return abs(a - b); }
vec4 weighed(vec4 a, vec4 b, vec4 c, vec4 d, vec4 e, vec4 f, vec4 g, vec4 h) {
  return apart(a, b) + apart(a, c) + apart(d, e) + apart(d, f) + 4.0 * apart(g, h);
}
bvec4 both(bvec4 a, bvec4 b) { return bvec4(a.x && b.x, a.y && b.y, a.z && b.z, a.w && b.w); }

void main() {
  vec2 scale = rect.zw * size.zw;
  vec2 at = (gl_FragCoord.xy - rect.xy) / scale;
  cell = ivec2(floor(at));
  vec2 p = at - floor(at);

  vec3 A = pick(-1, -1), B = pick(0, -1), C = pick(1, -1);
  vec3 D = pick(-1, 0), E = pick(0, 0), F = pick(1, 0);
  vec3 G = pick(-1, 1), H = pick(0, 1), I = pick(1, 1);

  // (the four corners at once: bottom right, top right, top left, bottom left)
  vec4 b = vec4(luma(B), luma(D), luma(H), luma(F));
  vec4 c = vec4(luma(C), luma(A), luma(G), luma(I));
  vec4 e = vec4(luma(E));
  vec4 d = b.yzwx, f = b.wxyz, g = c.zwxy, h = b.zwxy, i = c.wxyz;
  vec4 i4 = vec4(luma(pick(2, 1)), luma(pick(1, -2)), luma(pick(-2, -1)), luma(pick(-1, 2)));
  vec4 i5 = vec4(luma(pick(1, 2)), luma(pick(2, -1)), luma(pick(-1, -2)), luma(pick(-2, 1)));
  vec4 h5 = vec4(luma(pick(0, 2)), luma(pick(2, 0)), luma(pick(0, -2)), luma(pick(-2, 0)));
  vec4 f4 = h5.yzwx;

  vec4 across = vec4(1.0, -1.0, -1.0, 1.0) * p.y;
  vec4 fx = across + vec4(1.0, 1.0, -1.0, -1.0) * p.x;
  vec4 fx_left = across + vec4(0.5, 2.0, -0.5, -2.0) * p.x;
  vec4 fx_up = across + vec4(2.0, 0.5, -2.0, -0.5) * p.x;

  bvec4 corner = both(notEqual(e, f), notEqual(e, h));
  bvec4 edge = both(lessThan(weighed(e, c, g, i, h5, f4, h, f), weighed(h, d, i5, f, i4, b, e, i)), corner);
  bvec4 flat_left = both(both(notEqual(e, g), notEqual(d, g)), lessThanEqual(2.0 * apart(f, g), apart(h, c)));
  bvec4 flat_up = both(both(notEqual(e, c), notEqual(b, c)), greaterThanEqual(apart(f, g), 2.0 * apart(h, c)));

  vec4 soft = vec4(0.5 / max(scale.y, 1.0));
  const vec4 Co = vec4(1.5, 0.5, -0.5, 0.5);
  const vec4 Cx = vec4(1.0, 1.0, -0.5, 0.0);
  const vec4 Cy = vec4(2.0, 0.0, -1.0, 0.5);
  vec4 cut = smoothstep(Co - soft, Co + soft, fx);
  vec4 cut_left = smoothstep(Cx - soft, Cx + soft, fx_left) * vec4(flat_left);
  vec4 cut_up = smoothstep(Cy - soft, Cy + soft, fx_up) * vec4(flat_up);
  vec4 cover = max(cut, max(cut_left, cut_up)) * vec4(edge);

  bvec4 near_f = lessThanEqual(apart(e, f), apart(e, h));
  vec3 one = mix(mix(E, near_f.x ? F : H, cover.x), near_f.z ? D : B, cover.z);
  vec3 two = mix(mix(E, near_f.y ? B : F, cover.y), near_f.w ? H : D, cover.w);
  float pick_two = step(abs(luma(one) - e.x), abs(luma(two) - e.x));
  o_color = vec4(mix(one, two, pick_two) * level.x, 1.0);
}
