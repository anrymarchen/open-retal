'use strict';
// The war zone's walls, in the enhanced looks only. From outside the zone each pixel whose line
// of sight enters it passes through a see-through wall with a faint grid, so the way back is
// always in view; the further out the plane is, the less shows through. From inside there is
// nothing. A pass of its own over the finished picture: all of the zone lies behind the wall.
(function () {
  const EDGE = 32768, HEIGHT = 9000, GRID = 2048;
  const NEAR_SHADE = 0.25, FAR_SHADE = 0.85, FAR = 30000;

  // How solid the wall is from a plane at (x, z): 0 inside the zone.
  function wallShade(x, z) {
    const out = Math.max(x - EDGE, -EDGE - x, z - EDGE, -EDGE - z);
    return out <= 0 ? 0 : NEAR_SHADE + (FAR_SHADE - NEAR_SHADE) * Math.min(1, out / FAR);
  }

  const VERTEX = `#version 300 es
  uniform vec4 proj;
  out vec2 slope;
  void main() {
    vec2 at = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    slope = (at - proj.yw) / proj.xz;
    gl_Position = vec4(at, 0.0, 1.0);
  }`;
  const FRAGMENT = `#version 300 es
  precision highp float;
  uniform vec3 eye, right, up, ahead; uniform float shade;
  in vec2 slope;
  out vec4 colour;
  void main() {
    vec3 ray = right * slope.x + up * slope.y + ahead;
    // Where the line of sight enters the square of the zone.
    vec2 d = ray.xz + vec2(1e-6);
    vec2 a = (vec2(-${EDGE}.0) - eye.xz) / d, b = (vec2(${EDGE}.0) - eye.xz) / d;
    vec2 lo = min(a, b), hi = max(a, b);
    float t = max(lo.x, lo.y);
    if (t <= 0.0 || t > min(hi.x, hi.y)) discard;
    vec3 hit = eye + ray * t;
    if (hit.y < 0.0 || hit.y > ${HEIGHT}.0) discard;
    vec2 at = vec2(lo.x > lo.y ? hit.z : hit.x, hit.y) / ${GRID}.0;
    vec2 width = max(fwidth(at), vec2(1e-5));
    vec2 line = 1.0 - min(abs(fract(at - 0.5) - 0.5) / width, 1.0);
    float grid = max(line.x, line.y);
    float top = 1.0 - smoothstep(${HEIGHT * 0.7}.0, ${HEIGHT}.0, hit.y);
    colour = vec4(mix(vec3(0.62, 0.70, 0.80), vec3(0.95, 0.98, 1.0), grid), (shade + 0.3 * grid * (1.0 - shade)) * top);
  }`;

  const api = { wallShade, VERTEX, FRAGMENT };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Wall = api;
})();
