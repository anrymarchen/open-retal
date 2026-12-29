'use strict';
// Soft shallows in the enhanced looks: the water around islands with soft edges.
(function () {
  // Soft clouds: one flat sheet a cloud, its see-through taken from a picture of the cloud's own
  // outline, blurred, with the edge broken up by noise. The noise is fixed to the cloud.
  const PAD = 1.35; // the sheet reaches past the outline, for the soft edge
  const CLOUD_VERTEX = `#version 300 es
  layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in float seed;
  uniform vec3 eye; uniform mat3 turn; uniform vec4 proj; uniform float nearPlane;
  out vec3 rel; out float dist; out vec2 at; out float own;
  void main() {
    rel = vec3(pos.x, -pos.y, pos.z) - eye;
    vec3 v = turn * rel;
    gl_Position = vec4(proj.x * v.x + proj.y * v.z, proj.z * v.y + proj.w * v.z, v.z - 2.0 * nearPlane, v.z);
    dist = v.z; at = uv; own = seed;
  }`;
  // Joined to LOOK_COMMON (looks.js) for the noise, the haze and the sky's colours.
  const CLOUD_BODY = `
  in vec3 rel; in float dist; in vec2 at; in float own; uniform vec3 fade; uniform sampler2D outline; uniform vec2 extent;
  out vec4 result;
  void main() {
    gl_FragDepth = clamp(log2(1.0 + max(dist, 0.0)) / 19.0, 0.0, 1.0);
    float far = length(rel), away = max(abs(rel.x), abs(rel.z));
    vec2 p = (at - 0.5) * extent + own;
    float pixel = max(length(dFdx(p)), length(dFdy(p)));
    float n = 0.9 * patches(p, 800.0, pixel) + 0.5 * patches(p + 317.0, 320.0, pixel) + 0.25 * patches(p + 911.0, 130.0, pixel);
    float inside = texture(outline, at).r;
    float cover = smoothstep(0.1, 0.9, inside + n * 0.9 * smoothstep(0.0, 0.25, inside));
    float alpha = cover * clamp(0.62 + 0.7 * patches(p + 53.0, 1500.0, pixel), 0.0, 0.85);
    alpha *= 1.0 - smoothstep(fade.x, fade.y, away);
    if (alpha <= 0.004) discard;
    result = vec4(hazed(mix(horizon, vec3(1.0), 0.75) * mix(vec3(1.0), tint, 0.5), rel / max(far, 1e-3), far * 0.5), alpha);
  }`;

  // The outline of the cloud's model seen from above, blurred: white inside.
  function outline(model, document) {
    const xs = model.verts.map((v) => Math.abs(v[0])), zs = model.verts.map((v) => Math.abs(v[2]));
    const half = [Math.max(...xs) * PAD, Math.max(...zs) * PAD];
    const canvas = document.createElement('canvas');
    canvas.width = 256; canvas.height = 256;
    const g = canvas.getContext('2d');
    g.fillStyle = '#000'; g.fillRect(0, 0, 256, 256);
    g.filter = 'blur(13px)'; g.fillStyle = '#fff';
    g.beginPath();
    for (const f of model.faces) {
      if (f.v.length < 3) continue;
      const pts = f.v.map((i) => [128 + 128 * model.verts[i][0] / half[0], 128 + 128 * model.verts[i][2] / half[1]]);
      // The same way round for every face, so that faces seen twice do not undo each other.
      const turn = pts.reduce((sum, [x, y], i) => { const [u, v] = pts[(i + 1) % pts.length]; return sum + x * v - u * y; }, 0);
      (turn < 0 ? pts.reverse() : pts).forEach(([x, y], i) => (i ? g.lineTo(x, y) : g.moveTo(x, y)));
      g.closePath();
    }
    g.fill();
    return { canvas, half };
  }

  // The sheets: two triangles for each cloud at its place (x, height down, north).
  function sheets(places, half) {
    const data = new Float32Array(places.length * 36);
    let n = 0;
    for (const [x, y, z, id] of places) {
      const seed = id % 20000;
      for (const [u, v] of [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]]) {
        data.set([x + (2 * u - 1) * half[0], y, z + (2 * v - 1) * half[1], u, v, seed], n);
        n += 6;
      }
    }
    return data;
  }

  // Soft shallows: the water of the ground, as drawn so far, blurred over itself. Land, dots
  // and everything else not water-coloured is left alone and lends nothing to the water.
  const VERTEX = `#version 300 es
  uniform vec4 proj;
  out vec2 slope;
  void main() {
    vec2 at = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    slope = (at - proj.yw) / proj.xz;
    gl_Position = vec4(at, 0.0, 1.0);
  }`;
  // Joined to LOOK_COMMON (looks.js). The ground is drawn without its texture for this pass, so
  // that only the plain colours are blurred; the texture is laid on here, over the result.
  const SHALLOWS_BODY = `
  uniform sampler2D picture;
  uniform vec3 right, up, ahead; uniform float focal; // pixels
  uniform float shallows; uniform float soil; // which of the two to soften, 1 or 0
  in vec2 slope;
  out vec4 colour;
  // What a pixel is, by its colour with the look's tint taken out (a late sun makes water much
  // less blue): 1 water, 2 soil (sand, earth, grass and their darker patches), 0 neither, such as
  // the grey of roads and runways. Each kind is blurred with its own only.
  // The haze is taken out too (veil: the sky colour mixed in, and how much): far off it turns a
  // dark patch of soil bluer, and it was then left with hard edges (owner, 2026-12-29).
  int kind(vec3 c, vec4 veil) {
    c = max(c - veil.rgb * veil.a, 0.0) / ((1.0 - veil.a) * tint);
    // As dark as the scorched patches of a wreck: a thing, not soil (owner, 2026-12-29).
    if (max(c.r, max(c.g, c.b)) < 0.1) return 3;
    if (c.b > c.r * 1.2 && c.b > c.g * 1.02) return 1;
    float most = max(c.r, max(c.g, c.b));
    return c.b < most * 0.82 ? 2 : 0;
  }
  void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec3 c = texelFetch(picture, at, 0).rgb;
    vec3 ray = right * slope.x + up * slope.y + ahead;
    // How far along the ray the ground is, and the point of it, for the texture's size.
    float t = eye.y / max(-ray.y, 1e-5);
    vec3 rel = ray * t;
    float pixel = max(length(dFdx(rel)), length(dFdy(rel)));
    if (ray.y >= 0.0) discard;
    vec3 away = normalize(ray);
    vec4 veil = vec4(skyAt(normalize(vec3(away.x, 0.02, away.z))), hazeAt(length(rel)));
    int own = kind(c, veil);
    // A blur of the same width on the ground itself, so narrower further off.
    float radius = min(focal * 260.0 / t, focal * 0.04);
    if ((own == 1 ? shallows : own == 2 ? soil : 0.0) > 0.5 && radius >= 0.5) {
      vec3 sum = c; float n = 1.0;
      for (int i = 1; i <= 48; i++) {
        float a = float(i) * 2.39996, r = radius * sqrt(float(i) / 48.0);
        vec3 s = texelFetch(picture, clamp(at + ivec2(round(vec2(cos(a), sin(a)) * r)), ivec2(0), textureSize(picture, 0) - 1), 0).rgb;
        if (kind(s, veil) == own) { sum += s; n += 1.0; }
      }
      c = sum / n;
    }
    if (own != 1 && own != 3) c = mix(c, surface(c, eye.xz + rel.xz, normalize(ray), pixel), 1.0 - hazeAt(length(rel)));
    colour = vec4(c, 1.0);
  }`;

  const api = { VERTEX, SHALLOWS_BODY, CLOUD_VERTEX, CLOUD_BODY, outline, sheets };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Soft = api;
})();
