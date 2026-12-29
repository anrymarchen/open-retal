// A burning flare in the enhanced pictures: its own light, which the scene's sun and sky do not
// touch. A white-hot core, a warm halo and four thin rays, in place of the original's grey model.
static const char GLOW_VERTEX[] =
  "  uniform vec3 eye; uniform mat3 turn; uniform vec4 proj; uniform float nearPlane;\n"
  "  uniform vec3 pos; uniform float radius;\n"
  "  out vec2 at; out float dist;\n"
  "  void main() {\n"
  "    vec3 v = turn * (vec3(pos.x, -pos.y, pos.z) - eye);\n"
  "    at = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;\n"
  "    float r = max(radius, v.z * 0.02);\n" // far off it stays a point of light
  "    v.xy += at * r;\n"
  "    dist = max(v.z - r, 1.0);\n" // in front of the model it lights
  "    gl_Position = vec4(proj.x * v.x + proj.y * v.z, proj.z * v.y + proj.w * v.z, v.z - 2.0 * nearPlane, v.z);\n"
  "  }\n";
static const char GLOW_FRAGMENT[] =
  "  precision highp float;\n"
  "  uniform float strength;\n"
  "  in vec2 at; in float dist; out vec4 colour;\n"
  "  void main() {\n"
  "    gl_FragDepth = log2(1.0 + dist) / 19.0;\n"
  "    float d = length(at);\n"
  "    if (d >= 1.0) discard;\n"
  "    float core = 1.0 - smoothstep(0.09, 0.2, d);\n"
  "    float halo = pow(max(1.0 - d / 0.6, 0.0), 2.0) * strength;\n"
  "    vec2 wide = fwidth(at);\n" // a pixel or two, at any size
  "    vec2 line = 1.0 - smoothstep(0.6 * wide, 1.8 * wide, abs(at));\n"
  "    float ray = max(line.x, line.y) * (1.0 - d * d) * strength;\n"
  "    float cover = max(core, max(halo * 0.75, ray));\n" // the halo covers some, to stay warm over blue
  "    vec3 warm = mix(vec3(1.0, 0.55, 0.15), vec3(1.0, 0.97, 0.85), max(core, ray));\n"
  "    colour = vec4(warm * cover + vec3(0.25, 0.14, 0.03) * halo, cover);\n" // premultiplied
  "  }\n";
