'use strict';
// Looks for the enhanced picture: the original shapes and colours with light, haze, sky, water
// and a little texture worked out per pixel.

// sun: bearing and height in degrees. haze: distance where it sets in and its limit (below 1 the
// horizon stays visible). light: how much slopes differ. texture, water: strengths, 0 is off.
// shadow: darkness of shadows thrown by objects.
// texture: spots on the ground (intact objects get a fifth); wreck: the rough spots of destroyed objects. Colours are 0..1; null keeps the game's sky.
// hazeClear: distance with no haze at all. faithful: 1 keeps the average colour of every surface
// the game's own (texture, water and slopes only spread around it).
const LOOKS = {
  clear: {
    name: 'Enhanced', hazeClear: 16000, faithful: 1,
    sun: [140, 48], sunColour: [1, 0.96, 0.86], glow: 0.35, disc: 0.5,
    horizon: null, zenith: null, haze: 26000, hazeLimit: 0.72,
    light: 0.45, tint: [1, 1, 1], texture: 0, wreck: 0, water: 0.35, shadow: 0,
  },
  evening: {
    name: 'Enhanced+ (sunset ride)',
    sun: [215, 13], sunColour: [1, 0.66, 0.38], glow: 0.5, disc: 1,
    horizon: [0.84, 0.69, 0.6], zenith: [0.24, 0.36, 0.6], haze: 23000, hazeLimit: 0.74,
    light: 0.85, tint: [1.0, 0.89, 0.78], texture: 0.09, wreck: 0.3, water: 0.9, shadow: 0.4,
  },
  rich: {
    name: 'Enhanced+ (misty morning)',
    sun: [140, 42], sunColour: [1, 0.95, 0.82], glow: 0.5, disc: 1,
    horizon: [0.7, 0.81, 0.9], zenith: [0.13, 0.34, 0.68], haze: 24000, hazeLimit: 0.8,
    light: 0.75, tint: [1, 1, 0.97], texture: 0.12, wreck: 0.45, water: 1, shadow: 0.45,
  },
  rich2: null,
};
// Version 2: haze only far away, and colours that average to the original.
const second = (look, name) => ({ ...look, name, tint: [1, 1, 1], hazeClear: 16000, faithful: 1 });
LOOKS.rich2 = second(LOOKS.rich, 'Enhanced+ (clear skies)');
// What fades with distance, in the looks only. Ground dots reach further than in the original.
var CLUTTER_REACH = 7168; // the original's is 3584
const FAR_FADE = [20000, 32000]; // unlimited distance: objects further off are not seen
// Clouds come out of the distance: faded in before the edge of where they are drawn (reach, to a
// cloud's middle), by half the cloud's size, so that none appears with a jump.
function cloudFade(reach, size) {
  const end = reach - size / 2;
  return [0.6 * end, end, 1];
}
// [from, to, square]: solid up to from, gone at to; square as the original's range is.
// reach: the original's drawing range, or 0 for unlimited.
function fades(reach) {
  const edge = reach ? [0.75 * reach, reach, 1] : null;
  return {
    clutter: [0.5 * CLUTTER_REACH, CLUTTER_REACH, 1],
    flat: edge || [0, 0, 0], // the land itself stays with unlimited distance
    objects: edge || [...FAR_FADE, 0],
    none: [0, 0, 0],
  };
}
// How much of the sky's colour a thing at this distance takes (the shaders' hazeAt).
function hazeAt(look, far) {
  return look.hazeLimit * (1 - Math.exp(-((Math.max(far - (look.hazeClear || 0), 0) / look.haze) ** 1.5)));
}
// The direction to the sun as (east, up, north).
function sunDirection([bearing, height]) {
  const b = bearing * Math.PI / 180, h = height * Math.PI / 180;
  return [Math.sin(b) * Math.cos(h), Math.sin(h), Math.cos(b) * Math.cos(h)];
}
// Sky colours of a look; without its own they come from the game's sky colour (0..1).
function skyColours(look, sky) {
  return {
    horizon: look.horizon || sky.map((v) => v + (1 - v) * 0.4),
    zenith: look.zenith || sky.map((v, i) => v * [0.62, 0.74, 0.92][i]),
  };
}

// Shaders. var: the renderer names them again in the bundled page.
var LOOK_COMMON = `#version 300 es
  precision highp float; precision highp int;
  uniform vec3 eye; uniform vec3 sun; uniform vec3 sunColour; uniform vec3 horizon; uniform vec3 zenith; uniform vec3 tint;
  uniform float glow; uniform float disc; uniform float haze; uniform float hazeLimit; uniform float light;
  uniform float textured; uniform float wreckage; uniform float water; uniform float time; uniform float hazeClear; uniform float faithful;
  vec3 skyAt(vec3 d) {
    vec3 c = mix(horizon, zenith, 1.0 - exp(-max(d.y, 0.0) * 3.2));
    float s = max(dot(d, sun), 0.0);
    return c + sunColour * (glow * (0.22 * pow(s, 6.0) + 0.45 * pow(s, 90.0)) + disc * smoothstep(0.9993, 0.9997, s));
  }
  float hazeAt(float far) { return hazeLimit * (1.0 - exp(-pow(max(far - hazeClear, 0.0) / haze, 1.5))); }
  // Far things take the colour of the sky low above the horizon behind them.
  vec3 hazed(vec3 c, vec3 d, float far) {
    return mix(c, skyAt(normalize(vec3(d.x, 0.02, d.z))), hazeAt(far));
  }
  float hash(ivec2 p) {
    uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffu) / 65535.0;
  }
  float noise(vec2 p) {
    ivec2 i = ivec2(floor(p)); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + ivec2(1, 0)), f.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), f.x), f.y);
  }
  // Noise of one size around 0, gone before it gets finer than a pixel.
  float patches(vec2 p, float size, float pixel) { return (noise(p / size) - 0.5) * (1.0 - smoothstep(0.25, 0.8, pixel / size)); }
  // Gradient noise: each lattice point's share is as much above 0 as below, so however wide
  // the area, it averages to 0. Plain noise leaves large light and dark regions.
  float slant(ivec2 i, vec2 f) { float a = hash(i) * 6.2831853; return dot(vec2(cos(a), sin(a)), f); }
  float balanced(vec2 p) {
    ivec2 i = ivec2(floor(p)); vec2 f = fract(p), s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return 1.2 * mix(mix(slant(i, f), slant(i + ivec2(1, 0), f - vec2(1.0, 0.0)), s.x),
      mix(slant(i + ivec2(0, 1), f - vec2(0.0, 1.0)), slant(i + ivec2(1, 1), f - vec2(1.0)), s.x), s.y);
  }
  // Light and dark spots on land and objects.
  float spots(vec2 p, float size, float pixel) {
    return faithful > 0.5 ? balanced(p / size) * (1.0 - smoothstep(0.2, 0.7, pixel / size)) : patches(p, size, pixel);
  }
  bool wet(vec3 c) { return c.b > c.r * 1.25 && c.b > c.g * 1.05; }
  // Land and water seen from above at p (east, north), in direction d.
  vec3 surface(vec3 c, vec2 p, vec3 d, float pixel) {
    if (wet(c)) {
      vec2 a = p + time * vec2(9.0, 5.0), b = p - time * vec2(4.0, 11.0);
      vec2 slope = vec2(patches(a, 46.0, pixel) + patches(b, 17.0, pixel), patches(b, 39.0, pixel) + patches(a, 14.0, pixel));
      vec3 n = normalize(vec3(slope.x * 0.22, 1.0, slope.y * 0.22)), r = reflect(d, n);
      r.y = abs(r.y);
      float mirror = 0.06 + 0.6 * pow(1.0 - max(-d.y, 0.0), 4.0);
      vec3 mirrored = mix(horizon, zenith, 1.0 - exp(-r.y * 3.2));
      float s = max(dot(r, sun), 0.0);
      vec3 glint = sunColour * water * (0.55 * pow(s, 220.0) + 0.12 * pow(s, 18.0));
      // Only what the waves change against still water, around the game's colour.
      if (faithful > 0.5) return c * (1.0 + 0.25 * min(water, 0.35) * spots(p, 1400.0, pixel))
        + (mirrored - mix(horizon, zenith, 1.0 - exp(-abs(d.y) * 3.2))) * mirror * water + glint;
      vec3 deep = c * mix(vec3(1.0), vec3(0.62, 0.8, 0.92), water) * (1.0 + 0.25 * water * patches(p, 1400.0, pixel));
      return mix(deep, mirrored, mirror * water) + glint;
    }
    float n = 0.8 * spots(p, 1500.0, pixel) + 0.6 * spots(p, 310.0, pixel) + 0.45 * spots(p, 62.0, pixel) + 0.35 * spots(p, 13.0, pixel);
    return c * (1.0 + textured * n) + vec3(0.03, 0.015, -0.02) * textured * spots(p + 900.0, 2300.0, pixel);
  }`;

var LOOK_SKY_VERTEX = `#version 300 es
  uniform vec4 proj; uniform vec3 right; uniform vec3 up; uniform vec3 ahead; out vec3 ray;
  void main() {
    vec2 at = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    ray = right * (at.x - proj.y) / proj.x + up * (at.y - proj.w) / proj.z + ahead;
    gl_Position = vec4(at, 0.0, 1.0);
  }`;
var LOOK_SKY_FRAGMENT = LOOK_COMMON + `
  in vec3 ray; uniform vec3 ground; out vec4 result;
  void main() {
    vec3 d = normalize(ray);
    float below = clamp(0.5 - ray.y / max(fwidth(ray.y), 1e-9), 0.0, 1.0);
    vec3 c = skyAt(d);
    if (below > 0.0) {
      float far = min(eye.y / max(-d.y, 1e-5), 400000.0);
      vec2 p = eye.xz + d.xz * far;
      float pixel = far * length(fwidth(d)) / max(-d.y, 0.02);
      c = mix(c, hazed(surface(ground, p, d, pixel) * tint, d, far), below);
    }
    result = vec4(c, 1.0);
  }`;
var LOOK_VERTEX = `#version 300 es
  layout(location=0) in vec3 pos; layout(location=1) in vec3 col; layout(location=2) in float bias;
  layout(location=3) in vec2 shift; layout(location=4) in float wreck;
  uniform vec3 eye; uniform mat3 turn; uniform vec4 proj; uniform float nearPlane; uniform vec2 view;
  uniform vec3 sun; uniform float thrown; uniform vec3 soft; uniform float reach;
  out vec3 colour; out float dist; out vec3 rel; out float wrecked;
  void main() {
    vec3 at = vec3(pos.x, pos.y, -pos.z);
    if (thrown > 0.0) {
      float h = max(at.y, 0.0); at -= sun * (h / sun.y); at.y = 0.0;
      // A soft shadow's copies, from suns a little apart, spread with height and are sharp on the
      // ground. For things in the air reach stops the spreading: a high plane's would part into many.
      if (soft.y > 0.0) at.xz += (sun.xz / sun.y - soft.xz / soft.y) * min(h, reach);
    }
    rel = at - eye;
    vec3 v = turn * rel;
    gl_Position = vec4(proj.x * v.x + proj.y * v.z, proj.z * v.y + proj.w * v.z, v.z - 2.0 * nearPlane, v.z);
    gl_Position.xy += shift * vec2(2.0, -2.0) / view * v.z;
    colour = col; dist = v.z + bias; wrecked = wreck;
    // The black patches of a wreck are ground, not things: they throw no shadow.
    if (thrown > 0.0 && wreck > 0.5 && max(col.r, max(col.g, col.b)) < 0.05) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  }`;
// kind: 0 ground, 1 objects, 2 shadows, 3 clouds, 4 explosions, 5 ground dots.
// fade: [from, to, square].
var LOOK_FRAGMENT = LOOK_COMMON + `
  // Finer in version 2, so that even a small object holds enough spots to average out.
  float grain(vec2 q, float pixel) { return spots(q, faithful > 0.5 ? 80.0 : 190.0, pixel) + spots(q, faithful > 0.5 ? 30.0 : 37.0, pixel); }
  // Texture of an object at world point w (east, up, north), laid on by the way its face looks:
  // tops from above, walls along the wall and the height.
  float skin(vec3 w, vec3 n, float pixel) {
    vec3 k = n * n; k *= k; k /= k.x + k.y + k.z;
    float g = 0.0;
    if (k.y > 0.01) g += k.y * grain(w.xz, pixel);
    if (k.x > 0.01) g += k.x * grain(w.zy, pixel);
    if (k.z > 0.01) g += k.z * grain(w.xy, pixel);
    return g;
  }
  // The average sunlight over all compass directions of a face tilted like n.
  float around(vec3 n) {
    float a = n.y * sun.y, b = sqrt(max(1.0 - n.y * n.y, 0.0)) * length(sun.xz);
    if (a >= b) return a;
    if (a <= -b) return 0.0;
    return (a * acos(-a / b) + sqrt(b * b - a * a)) / 3.14159265;
  }` + `
  uniform vec3 ground;
  in vec3 colour; in float dist; in vec3 rel; in float wrecked; uniform vec3 fade; uniform float opacity; uniform int kind; out vec4 result;
  uniform sampler2D under; uniform float tinted; // shadows that keep the colour under them
  void main() {
    gl_FragDepth = clamp(log2(1.0 + max(dist, 0.0)) / 19.0, 0.0, 1.0);
    float far = length(rel);
    vec3 d = rel / max(far, 1e-3), c = colour;
    vec2 p = eye.xz + rel.xz;
    float pixel = max(length(dFdx(rel)), length(dFdy(rel)));
    float away = fade.z > 0.5 ? max(abs(rel.x), abs(rel.z)) : length(rel.xz);
    float shown = fade.y > 0.0 ? 1.0 - smoothstep(fade.x, fade.y, away) : 1.0;
    if (shown <= 0.0) discard;
    if (wrecked < 0.0) shown *= -wrecked; // a line thinner than a pixel
    if (kind == 2) {
      vec3 shade = vec3(0.0);
      // The weaker parts of the colour lose more than the strongest, as in the clouds' shade.
      if (tinted > 0.5) {
        vec3 g = texelFetch(under, ivec2(gl_FragCoord.xy), 0).rgb;
        shade = g * (0.45 - 0.35 * (1.0 - g / max(max(g.r, max(g.g, g.b)), 0.01)));
      }
      result = vec4(shade, opacity * shown * (1.0 - hazeAt(far))); return;
    }
    if (kind == 4) { result = vec4(hazed(c, d, far), opacity); return; } // they light themselves
    if (kind == 3) {
      float n = 0.6 * noise(p / 520.0) + 0.4 * noise(p / 170.0);
      result = vec4(hazed(mix(horizon, vec3(1.0), 0.75) * mix(vec3(1.0), tint, 0.5), d, far * 0.5), clamp(0.25 + 0.75 * n, 0.0, 0.9) * shown);
      return;
    }
    vec3 n = cross(dFdx(rel), dFdy(rel));
    float size = length(n);
    float slope = 1.0;
    vec3 facing = vec3(0.0, 1.0, 0.0);
    // Kept within limits: the original colours already have some shading painted in.
    if (size > 1e-7) { // lines and dots have no side to light
      n /= size; if (dot(n, d) > 0.0) n = -n;
      facing = n;
      slope = faithful > 0.5 ? clamp(1.0 + light * (max(dot(n, sun), 0.0) - around(n)) / max(sun.y, 0.45), 0.6, 1.5)
        : clamp((1.0 - light + light * max(dot(n, sun), 0.0) / max(sun.y, 0.45)) / (1.0 - light + light * sun.y / max(sun.y, 0.45)), 0.68, 1.4);
    }
    // The black patches of a wreck become scorched ground: as dark, and even, so that their edges
    // stay sharp (owner, 2026-12-29: the soft mottling read as blur).
    if (wrecked > 0.5 && max(c.r, max(c.g, c.b)) < 0.05) {
      c = vec3(0.055, 0.048, 0.04);
    }
    else if (kind == 0 && wrecked > 0.5) c = surface(c, p, d, pixel) * (1.0 + 0.6 * wreckage * grain(p, pixel)); // rubble lying flat
    else if (kind == 0 || kind == 5) c = surface(c, p, d, pixel);
    else c *= 1.0 + (wrecked > 0.5 ? 0.6 * wreckage : 0.2 * textured) * skin(eye + rel, facing, pixel);
    vec3 seen = hazed(c * slope * tint, d, far);
    // Things that stand up come out of the mist solid: first the colour of the hazy land they stand on, all
    // over, then their own. Only where they have all but that colour does what lies behind show through.
    if (kind == 1 && fade.y > 0.0) {
      float veil = smoothstep(fade.x, fade.y, away);
      seen = mix(seen, hazed(ground * tint, d, far), veil);
      result = vec4(seen, opacity * (wrecked < 0.0 ? -wrecked : 1.0) * (1.0 - smoothstep(mix(fade.x, fade.y, 0.8), fade.y, away))); return;
    }
    result = vec4(seen, opacity * shown);
  }`;
if (typeof module !== 'undefined') module.exports = { LOOKS, hazeAt, fades, cloudFade, LOOK_COMMON, CLUTTER_REACH, sunDirection, skyColours, LOOK_SKY_VERTEX, LOOK_SKY_FRAGMENT, LOOK_VERTEX, LOOK_FRAGMENT };
