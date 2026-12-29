#version 460
layout(binding = 0) uniform sampler2D u_picture;
layout(std140, binding = 0) uniform Params {
  vec4 rect;  // where the picture is on the screen, in screen pixels: x, y, width, height
  vec4 size;  // the picture: width, height, 1 / width, 1 / height
  vec4 level; // x: brightness (lower while paused)
};
layout(location = 0) out vec4 o_color;

// Hard pixels at any scale. At a whole scale every screen pixel is exactly one of the game's; between whole scales
// only the screen pixel an edge falls on is a mix of its two neighbours.
void main() {
  vec2 scale = rect.zw * size.zw;
  vec2 at = (gl_FragCoord.xy - rect.xy) / scale - 0.5;
  vec2 cell = floor(at);
  vec2 mixed = clamp((at - cell - 0.5) * scale + 0.5, 0.0, 1.0);
  o_color = vec4(texture(u_picture, (cell + 0.5 + mixed) * size.zw).rgb * level.x, 1.0);
}
