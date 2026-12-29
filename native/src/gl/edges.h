// The rough test options for the enhanced pictures (owner, 2026-12-29), ours and not in the
// JavaScript: corner shading, a light line along sharp edges and soft cloud shadows. One pass over
// the finished solid things, from their depths; flat ground writes none, so it is worked out here.
#ifndef ORT_EDGES_H
#define ORT_EDGES_H

enum { EDGE_CLOUDS = 48 };

static const char EDGES_VERTEX[] =
  "void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n";
static const char EDGES_FRAGMENT[] =
  "precision highp float; precision highp sampler2D;\n"
  "uniform sampler2D depths; uniform vec4 proj; uniform float nearPlane; uniform vec2 size;\n"
  "uniform vec3 eye, right, up, ahead; uniform float corners, lines;\n"
  "uniform int count; uniform vec4 spots[48]; uniform vec2 spread, fall;\n" // spots: east, north of the eye, height
  "uniform sampler2D colours; uniform float shading;\n" // shading: 1 the darkening, 0 the highlight
  "out vec4 result;\n"
  // Uneven edges for a cloud's shadow, so that neighbours keep gaps between them.
  "float lump(vec2 p) {\n"
  "  vec2 i = floor(p), f = fract(p);\n"
  "  f = f * f * (3.0 - 2.0 * f);\n"
  "  vec4 h = fract(sin(vec4(dot(i, vec2(12.9898, 78.233)), dot(i + vec2(1.0, 0.0), vec2(12.9898, 78.233)),\n"
  "    dot(i + vec2(0.0, 1.0), vec2(12.9898, 78.233)), dot(i + vec2(1.0), vec2(12.9898, 78.233)))) * 43758.5453);\n"
  "  return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y) - 0.5;\n"
  "}\n"
  "vec3 ray(vec2 px) { vec2 n = px / size * 2.0 - 1.0; return right * ((n.x - proj.y) / proj.x) + up * ((n.y - proj.w) / proj.z) + ahead; }\n"
  // 1 / distance ahead: affine across a flat surface, so its bend says where surfaces meet.
  "float q(vec2 px) {\n"
  "  float d = texelFetch(depths, ivec2(clamp(px, vec2(0.0), size - 1.0)), 0).r;\n"
  // The things write log2(1 + distance) / 19 as their depth (highres/shared.h).
  "  if (d < 1.0) return 1.0 / max(exp2(d * 19.0) - 1.0, nearPlane);\n"
  "  return max(-ray(px).y, 0.0) / max(eye.y, 1.0);\n" // the ground, or 0 for the sky
  "}\n"
  // The bend round a pixel of a thing, over four directions: above 0 an inner corner, below 0 an
  // outer edge. reach: in map units, both how far round to look and how far from the pixel's own
  // distance a neighbour may be, so that nothing further off takes part.
  "float bend(vec2 px, float reach, float c, float sharp, float narrow, float wide) {\n"
  "  float sum = 0.0, focal = proj.x * size.x / 2.0, far = 1.0 / c, r = clamp(reach * focal * c, narrow, wide);\n"
  "  for (int i = 0; i < 4; i++) {\n"
  "    float a = float(i) * 0.785398;\n"
  "    vec2 o = vec2(cos(a), sin(a)) * r;\n"
  "    float l = q(px + o), m = q(px - o);\n"
  "    if (l <= 0.0 || m <= 0.0 || abs(1.0 / l - far) > reach * 1.5 || abs(1.0 / m - far) > reach * 1.5) continue;\n"
  "    float k = ((l + m) * 0.5 - c) / c * focal / r;\n"
  "    sum += sign(k) * max(abs(k) - sharp, 0.0);\n"
  "  }\n"
  "  return sum;\n"
  "}\n"
  "void main() {\n"
  "  vec2 px = gl_FragCoord.xy;\n"
  "  float c = q(px);\n"
  "  if (c <= 0.0) discard;\n"
  "  float far = 1.0 / c, step = max(size.y / 500.0, 1.0);\n"
  // Only pixels of things are shaded or lit: never the ground.
  "  bool thing = texelFetch(depths, ivec2(px), 0).r < 1.0;\n"
  "  vec3 w = ray(px) * far + vec3(0.0, eye.y, 0.0);\n" // east and north of the eye, height over ground
  "  float dark = 0.0, light = 0.0;\n"
  "  if (thing && corners > 0.0) {\n"
  "    float sum = max(bend(px, 4.0, c, 0.05, step, 8.0 * step), 0.0) + max(bend(px, 10.0, c, 0.05, 2.0 * step, 16.0 * step), 0.0)\n"
  "      + max(bend(px, 22.0, c, 0.05, 3.0 * step, 32.0 * step), 0.0);\n"
  "    dark = min(sum * 0.2, 0.25) * (1.0 - smoothstep(1500.0, 4000.0, far));\n"
  "  }\n"
  // The highlight: only near by, fading in; soft across (two widths) and uneven along the edge.
  "  float near = 1.0 - smoothstep(1800.0, 4000.0, far);\n"
  "  if (thing && lines > 0.0 && near > 0.0) {\n"
  "    float thin = max(-bend(px, 2.0, c, 0.1, step, 2.0 * step), 0.0), broad = max(-bend(px, 6.0, c, 0.1, 2.5 * step, 6.0 * step), 0.0);\n"
  "    vec3 m = w + vec3(eye.x, 0.0, eye.z);\n" // of the map, so that it stays on the thing
  "    float vary = 0.6 + 0.4 * sin(dot(m, vec3(0.21, 0.13, 0.17))) * sin(dot(m, vec3(-0.07, 0.11, 0.09)) + 1.3)\n"
  "      + 0.25 * sin(dot(m, vec3(0.05, 0.19, -0.08)));\n"
  "    light = min((thin * 0.2 + broad * 0.125) * clamp(vary, 0.15, 1.2), 0.25) * near;\n"
  "  }\n"
  "  float shade = 0.0;\n"
  "  if (count > 0) {\n"
  "    for (int i = 0; i < count; i++) {\n"
  "      float drop = spots[i].z - w.y;\n"
  "      if (drop <= 0.0) continue;\n"
  "      vec2 d = (w.xz - spots[i].xy - fall * drop) / spread;\n"
  "      float ragged = length(d) + 0.7 * lump(d * 2.3 + spots[i].w * 7.31) + 0.35 * lump(d * 5.1 + spots[i].w * 3.17);\n"
  "      shade = max(shade, 1.0 - smoothstep(0.3, 1.3, ragged));\n"
  "    }\n"
  "    shade *= 1.0 - smoothstep(12000.0, 30000.0, far);\n"
  "  }\n"
  // Shade keeps the colour of what it falls on: the weaker parts of the colour lose more than the
  // strongest, so sand stays sandy and the sea turns deeper blue (owner, 2026-12-29).
  "  if (shading > 0.0) {\n"
  "    vec3 c = texelFetch(colours, ivec2(px), 0).rgb;\n"
  "    vec3 weak = 1.0 - c / max(max(c.r, max(c.g, c.b)), 0.01);\n"
  "    result = vec4((1.0 - shade * (0.07 + 0.16 * weak)) * (1.0 - dark * (0.7 + 0.5 * weak)), 1.0);\n"
  "  } else result = vec4(1.0, 1.0, 1.0, light);\n"
  "}\n";
#endif
