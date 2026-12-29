#version 460
layout(binding = 0) uniform sampler2D u_picture;
layout(std140, binding = 0) uniform Params {
  vec4 rect;  // where the picture is on the screen, in screen pixels: x, y, width, height
  vec4 size;  // the picture: width, height, 1 / width, 1 / height
  vec4 level; // x: brightness (lower while paused)
};
layout(location = 0) out vec4 o_color;

// A cathode ray tube: each line of the game is a beam that is wider where it is brighter, mixed in linear light,
// behind a fine aperture grille.
vec3 linear(vec3 c) { return c * c * (c * 0.305306 + 0.682171) + c * 0.012523; }

vec3 line_at(float x, float row) {
  if (row < 0.0 || row >= size.y) return vec3(0.0);
  float scale = rect.z * size.z;
  float cell = floor(x - 0.5);
  float part = x - 0.5 - cell;
  part = smoothstep(0.0, 1.0, clamp((part - 0.5) * scale * 0.6 + 0.5, 0.0, 1.0));
  int y = int(row);
  int last = int(size.x) - 1;
  vec3 left = texelFetch(u_picture, ivec2(clamp(int(cell), 0, last), y), 0).rgb;
  vec3 right = texelFetch(u_picture, ivec2(clamp(int(cell) + 1, 0, last), y), 0).rgb;
  return mix(linear(left), linear(right), part);
}

vec3 beam(vec3 c, float away) {
  vec3 width = mix(vec3(0.27), vec3(0.42), sqrt(c));
  vec3 d = vec3(away) / width;
  return c * exp(-0.5 * d * d);
}

void main() {
  vec2 pixel = gl_FragCoord.xy - rect.xy;
  vec2 at = pixel * size.xy / rect.zw;
  float row = floor(at.y);
  float into = at.y - row - 0.5;
  float side = into < 0.0 ? -1.0 : 1.0;
  vec3 light = beam(line_at(at.x, row), into) + beam(line_at(at.x, row + side), 1.0 - abs(into));
  int stripe = int(mod(pixel.x, 3.0));
  vec3 grille = stripe == 0 ? vec3(1.0, 0.72, 0.72) : stripe == 1 ? vec3(0.72, 1.0, 0.72) : vec3(0.72, 0.72, 1.0);
  light *= grille * 1.45;
  light = light / (1.0 + max(light - 0.8, 0.0) * 0.6);
  vec3 shown = max(1.055 * pow(max(light, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, vec3(0.0));
  o_color = vec4(shown * level.x, 1.0);
}
