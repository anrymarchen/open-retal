'use strict';
// Draws the outside view with WebGL 2 at the size of the context's canvas. Knows nothing of
// the page: it gets a context, the data and the view state.
if (typeof require === 'function') var { buildScene, createStream, projection, viewOf, STRIDE } = require('./scene');
if (typeof require === 'function') var { viewRules } = require('../classic/world');
if (typeof require === 'function') var { viewReach } = require('../classic/range');
if (typeof require === 'function') var { sunDirection, skyColours, fades, cloudFade, LOOK_COMMON, CLUTTER_REACH, LOOK_SKY_VERTEX, LOOK_SKY_FRAGMENT, LOOK_VERTEX, LOOK_FRAGMENT } = require('./looks');

const SOFT_PASSES = 14, SOFT_SPREAD = 0.045; // soft shadows: suns in a small circle (radians)
const SEE_THROUGH = 0.5; // clouds and shadows: the original draws every other pixel

// Sky or ground by the direction of each pixel's ray, with a smooth horizon.
const BACKGROUND_VERTEX = `#version 300 es
  uniform vec4 proj; uniform vec3 vertical; // height of the right, up and forward directions
  out float rise;
  void main() {
    vec2 at = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    rise = (at.x - proj.y) / proj.x * vertical.x + (at.y - proj.w) / proj.z * vertical.y + vertical.z;
    gl_Position = vec4(at, 0.0, 1.0);
  }`;
const BACKGROUND_FRAGMENT = `#version 300 es
  precision highp float;
  in float rise; uniform vec3 ground; uniform vec3 sky; out vec4 result;
  void main() {
    float below = clamp(0.5 - rise / max(fwidth(rise), 1e-9), 0.0, 1.0);
    result = vec4(mix(sky, ground, below), 1.0);
  }`;
const VERTEX = `#version 300 es
  layout(location=0) in vec3 pos; layout(location=1) in vec3 col; layout(location=2) in float bias;
  layout(location=3) in vec2 shift;
  uniform vec3 eye; uniform mat3 turn; uniform vec4 proj; uniform float nearPlane; uniform vec2 view;
  out vec3 colour; out float dist;
  void main() {
    vec3 v = turn * vec3(pos.x - eye.x, pos.y - eye.y, -pos.z - eye.z);
    gl_Position = vec4(proj.x * v.x + proj.y * v.z, proj.z * v.y + proj.w * v.z, v.z - 2.0 * nearPlane, v.z);
    gl_Position.xy += shift * vec2(2.0, -2.0) / view * v.z;
    colour = col; dist = v.z + bias;
  }`;
// Logarithmic depth: the world is 65 000 units wide, details a few units.
const FRAGMENT = `#version 300 es
  precision highp float;
  in vec3 colour; in float dist; uniform float opacity; out vec4 result;
  void main() {
    gl_FragDepth = clamp(log2(1.0 + max(dist, 0.0)) / 19.0, 0.0, 1.0);
    result = vec4(colour, opacity);
  }`;

function createRenderer(gl) {
  const build = (vertex, fragment) => {
    const program = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const s = gl.createShader(type);
      gl.shaderSource(s, source);
      gl.compileShader(s);
      gl.attachShader(program, s);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
    const uniforms = {};
    for (let i = gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS) - 1; i >= 0; i--) {
      const { name } = gl.getActiveUniform(program, i);
      uniforms[name] = gl.getUniformLocation(program, name);
    }
    return { program, uniforms };
  };
  const background = build(BACKGROUND_VERTEX, BACKGROUND_FRAGMENT), world = build(VERTEX, FRAGMENT);
  const empty = gl.createVertexArray(), array = gl.createVertexArray(), buffer = gl.createBuffer();
  gl.bindVertexArray(array);
  gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
  [[3, 0], [3, 3], [1, 6], [2, 7], [1, 9]].forEach(([n, offset], i) => {
    gl.enableVertexAttribArray(i);
    gl.vertexAttribPointer(i, n, gl.FLOAT, false, STRIDE * 4, offset * 4);
  });
  const stream = createStream(), turn = new Float32Array(9);
  let held = 0; // floats the GPU buffer has room for
  let enhanced = null; // programs of the enhanced looks, built when first used
  let wall = null, soft = null, copy = null;
  let puff = null; // soft clouds: program, outline picture and sheets, made when first used
  const KIND = { flat: 0, solid: 1, shadows: 2, clouds: 3, bursts: 4, clutter: 5 };

  function render(data, state, options = {}) {
    const { VIEW_W, VIEW_H, GROUND, SKY } = viewRules();
    const { look } = options;
    // Outside the war zone an enhanced look shows the zone through its walls, all of it.
    const walls = typeof require === 'function' ? require('./wall') : globalThis.Wall;
    const shade = look ? walls.wallShade(state.x, state.z) : 0;
    if (shade) options = { ...options, unlimited: true };
    const tries = typeof require === 'function' ? require('./soft') : globalThis.Soft;
    if (look) state = { ...state, ownShadows: true };
    if (look && look.shadow) {
      const [east, up, north] = sunDirection(look.sun);
      state = { ...state, sunFall: [-east / up, -north / up] };
    }
    const scene = buildScene(data, state, look ? { ...options, clutterReach: CLUTTER_REACH, linePixel: 320 / gl.drawingBufferWidth } : options, stream);
    if (look && !enhanced) enhanced = { background: build(LOOK_SKY_VERTEX, LOOK_SKY_FRAGMENT), world: build(LOOK_VERTEX, LOOK_FRAGMENT) };
    const sky = look ? enhanced.background : background, objects = look ? enhanced.world : world;
    // What both programs of a look need to know.
    const soften = options.softShallows || options.softGround;
    const describe = (u) => {
      const s = skyColours(look, data.palettes[state.theatre][viewRules().SKY].map((v) => v / 255));
      for (const [name, v] of Object.entries({ eye: viewOf(state).eye, sun: sunDirection(look.sun), sunColour: look.sunColour, tint: look.tint, ...s })) {
        if (u[name]) gl.uniform3f(u[name], v[0], v[1], v[2]);
      }
      for (const [name, v] of Object.entries({ glow: look.glow, disc: look.disc, haze: look.haze, hazeLimit: look.hazeLimit, light: look.light,
        textured: look.texture, wreckage: look.wreck, water: look.water, hazeClear: look.hazeClear || 0, faithful: look.faithful || 0, time: options.time || 0 })) if (u[name]) gl.uniform1f(u[name], v);
    };
    const p = projection(), { eye, right, up, forward } = viewOf(state), palette = data.palettes[state.theatre];
    gl.bindVertexArray(array);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    if (held < stream.data.length) { held = stream.data.length; gl.bufferData(gl.ARRAY_BUFFER, held * 4, gl.STREAM_DRAW); }
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, stream.data, 0, stream.length);

    gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.disable(gl.BLEND); gl.disable(gl.STENCIL_TEST);
    gl.depthMask(true); gl.stencilMask(0xff);
    gl.clear(gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
    gl.useProgram(sky.program);
    gl.bindVertexArray(empty);
    gl.uniform4f(sky.uniforms.proj, p.ax, p.bx, p.ay, p.by);
    gl.uniform3f(sky.uniforms.ground, ...palette[GROUND].map((v) => v / 255));
    if (look) {
      describe(sky.uniforms);
      if (soften) gl.uniform1f(sky.uniforms.textured, 0); // laid on after the blur
      gl.uniform3f(sky.uniforms.right, ...right); gl.uniform3f(sky.uniforms.up, ...up); gl.uniform3f(sky.uniforms.ahead, ...forward);
    } else {
      gl.uniform3f(sky.uniforms.vertical, right[1], up[1], forward[1]);
      gl.uniform3f(sky.uniforms.sky, ...palette[SKY].map((v) => v / 255));
    }
    gl.drawArrays(gl.TRIANGLES, 0, 3);

    gl.useProgram(objects.program);
    gl.bindVertexArray(array);
    const u = objects.uniforms;
    // Columns of the matrix whose rows are right, up and forward.
    for (let i = 0; i < 3; i++) { turn[3 * i] = right[i]; turn[3 * i + 1] = up[i]; turn[3 * i + 2] = forward[i]; }
    gl.uniformMatrix3fv(u.turn, false, turn);
    gl.uniform3f(u.eye, eye[0], eye[1], eye[2]);
    gl.uniform4f(u.proj, p.ax, p.bx, p.ay, p.by);
    gl.uniform1f(u.nearPlane, p.near);
    gl.uniform2f(u.view, VIEW_W, VIEW_H);
    gl.uniform1f(u.opacity, 1);
    const faded = look && fades(options.unlimited ? 0 : viewReach(eye[1]));
    const kind = (name) => {
      if (!look) return;
      gl.uniform1i(u.kind, KIND[name]);
      const by = { clutter: faded.clutter, flat: faded.flat, solid: faded.objects, shadows: faded.objects }[name] || faded.none;
      gl.uniform3f(u.fade, by[0], by[1], by[2]);
    };
    // What fades is blended over what lies behind it.
    const blend = () => { if (look) { gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); } };
    if (look) { describe(u); gl.uniform1f(u.thrown, 0); gl.uniform3f(u.ground, ...palette[GROUND].map((v) => v / 255)); }
    const draw = ([first, count]) => { if (count) gl.drawArrays(gl.TRIANGLES, first, count); };
    gl.enable(gl.CULL_FACE);
    gl.frontFace(gl.CW);
    blend();
    if (look) {
      kind('clutter');
      draw(scene.clutter);
      kind('flat');
      if (soften) gl.uniform1f(u.textured, 0);
      draw([scene.clutter[1], scene.flat[1] - scene.clutter[1]]);
      if (soften) {
        if (!soft) { soft = build(tries.VERTEX, LOOK_COMMON + tries.SHALLOWS_BODY); copy = gl.createTexture(); }
        gl.disable(gl.BLEND); gl.disable(gl.CULL_FACE);
        gl.bindTexture(gl.TEXTURE_2D, copy);
        gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGB, 0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight, 0);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        const v = soft.uniforms;
        gl.useProgram(soft.program);
        gl.bindVertexArray(empty);
        gl.uniform4f(v.proj, p.ax, p.bx, p.ay, p.by);
        gl.uniform3f(v.eye, ...eye); gl.uniform3f(v.right, ...right); gl.uniform3f(v.up, ...up); gl.uniform3f(v.ahead, ...forward);
        gl.uniform1f(v.focal, p.ax * gl.drawingBufferWidth / 2);
        describe(v);
        gl.uniform1f(v.shallows, options.softShallows ? 1 : 0); gl.uniform1f(v.soil, options.softGround ? 1 : 0);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        gl.useProgram(objects.program);
        gl.bindVertexArray(array);
        gl.enable(gl.CULL_FACE);
        gl.uniform1f(u.textured, look.texture);
      }
    } else draw(scene.flat);
    gl.disable(gl.BLEND);
    if (look && look.shadow) {
      // Objects thrown flat on the ground away from the sun, one layer per pixel.
      kind('shadows');
      gl.uniform1f(u.thrown, 1); gl.uniform1f(u.opacity, look.shadow);
      gl.disable(gl.CULL_FACE); gl.enable(gl.BLEND); gl.enable(gl.STENCIL_TEST);
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      gl.stencilOp(gl.KEEP, gl.KEEP, gl.REPLACE);
      if (options.softShadows) {
        // Several faint shadows from slightly different suns: one layer per pixel in each, so
        // together they are as dark as the hard one and their edges spread with height.
        const sun = sunDirection(look.sun), flat = Math.hypot(sun[0], sun[2]);
        const e1 = [sun[2] / flat, 0, -sun[0] / flat];
        const e2 = [sun[1] * e1[2], sun[2] * e1[0] - sun[0] * e1[2], -sun[1] * e1[0]];
        gl.uniform1f(u.opacity, 1 - (1 - look.shadow) ** (1 / SOFT_PASSES));
        gl.stencilMask(0x0f);
        for (let i = 0; i < SOFT_PASSES; i++) {
          const a = i * 2 * Math.PI / SOFT_PASSES, r = i % 2 ? 0.45 : 1;
          gl.uniform3f(u.soft, ...sun.map((v, k) => v + SOFT_SPREAD * r * (Math.cos(a) * e1[k] + Math.sin(a) * e2[k])));
          gl.stencilFunc(gl.NOTEQUAL, i + 1, 0x0f);
          gl.uniform1f(u.reach, 60); draw(scene.airCasters);
          gl.uniform1f(u.reach, 1e9); draw(scene.groundCasters);
        }
        gl.uniform3f(u.soft, 0, 0, 0);
        gl.stencilMask(0xff); gl.clear(gl.STENCIL_BUFFER_BIT);
      } else {
        gl.stencilFunc(gl.NOTEQUAL, 1, 1); gl.stencilMask(1);
        draw(scene.casters);
      }
      gl.stencilMask(0xff); gl.disable(gl.STENCIL_TEST); gl.disable(gl.BLEND); gl.enable(gl.CULL_FACE);
      gl.uniform1f(u.thrown, 0); gl.uniform1f(u.opacity, 1);
    }
    kind('solid');
    blend();
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
    draw(scene.solid);
    kind('bursts');
    draw(scene.bursts);

    // See-through: one layer per pixel for shadows and one for clouds, however many faces
    // overlap, as the original's every-other-pixel pattern does.
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    gl.enable(gl.STENCIL_TEST);
    gl.stencilOp(gl.KEEP, gl.KEEP, gl.REPLACE);
    gl.uniform1f(u.opacity, SEE_THROUGH);
    for (const [bit, range, name] of [[1, scene.shadows, 'shadows'], [2, scene.clouds, 'clouds']].slice(0, look ? 1 : 2)) {
      kind(name);
      if (look && look.shadow && name === 'shadows') gl.uniform1f(u.opacity, look.shadow);
      else gl.uniform1f(u.opacity, SEE_THROUGH);
      gl.stencilFunc(gl.NOTEQUAL, bit, bit);
      gl.stencilMask(bit);
      draw(range);
    }
    if (look) {
      // Clouds, faded in out of the distance.
      const reach = options.unlimited ? 32768 : Math.min(viewReach(eye[1]) + 4096, 16383);
      kind('clouds');
      gl.uniform3f(u.fade, ...cloudFade(reach, Math.max(data.cloud.size[0], data.cloud.size[2])));
      gl.uniform1f(u.opacity, SEE_THROUGH);
      gl.stencilFunc(gl.NOTEQUAL, 2, 2); gl.stencilMask(2);
      if (!options.softClouds) draw(scene.clouds);
      else if (scene.puffs.length) {
        if (!puff) {
          const model = data.models[data.cloud.levels.filter((l) => l[1] !== null).pop()[1]];
          const { canvas, half } = tries.outline(model, document);
          puff = { ...build(tries.CLOUD_VERTEX, LOOK_COMMON + tries.CLOUD_BODY), half, picture: gl.createTexture(), array: gl.createVertexArray(), buffer: gl.createBuffer() };
          gl.bindTexture(gl.TEXTURE_2D, puff.picture);
          gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, canvas);
          gl.generateMipmap(gl.TEXTURE_2D);
          for (const name of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, name, gl.CLAMP_TO_EDGE);
          gl.bindVertexArray(puff.array);
          gl.bindBuffer(gl.ARRAY_BUFFER, puff.buffer);
          [[3, 0], [2, 3], [1, 5]].forEach(([n, offset], i) => { gl.enableVertexAttribArray(i); gl.vertexAttribPointer(i, n, gl.FLOAT, false, 24, offset * 4); });
        }
        const sheets = tries.sheets(scene.puffs, puff.half), v = puff.uniforms;
        gl.useProgram(puff.program);
        describe(v);
        gl.uniformMatrix3fv(v.turn, false, turn);
        gl.uniform4f(v.proj, p.ax, p.bx, p.ay, p.by);
        gl.uniform1f(v.nearPlane, p.near);
        gl.uniform3f(v.fade, ...cloudFade(reach, Math.max(data.cloud.size[0], data.cloud.size[2])));
        gl.uniform2f(v.extent, 2 * puff.half[0], 2 * puff.half[1]);
        gl.bindTexture(gl.TEXTURE_2D, puff.picture);
        gl.bindVertexArray(puff.array);
        gl.bindBuffer(gl.ARRAY_BUFFER, puff.buffer);
        gl.bufferData(gl.ARRAY_BUFFER, sheets, gl.STREAM_DRAW);
        gl.disable(gl.STENCIL_TEST); gl.disable(gl.CULL_FACE); gl.depthMask(false);
        gl.drawArrays(gl.TRIANGLES, 0, sheets.length / 6);
        gl.depthMask(true);
        gl.enable(gl.STENCIL_TEST); gl.enable(gl.CULL_FACE);
        gl.useProgram(objects.program);
        gl.bindVertexArray(array);
        gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      }
    }
    gl.depthMask(true);
    gl.stencilMask(0xff);
    if (state.enemyShade > 0 && state.enemyShade < 1) {
      // The enemy while it fades: built again on its own and blended over the picture.
      const faint = buildScene(data, { ...state, ghosts: true }, { ...options, linePixel: 320 / gl.drawingBufferWidth }, stream);
      if (held < stream.data.length) { held = stream.data.length; }
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      gl.bufferData(gl.ARRAY_BUFFER, held * 4, gl.STREAM_DRAW);
      gl.bufferSubData(gl.ARRAY_BUFFER, 0, stream.data, 0, stream.length);
      gl.useProgram(objects.program);
      gl.bindVertexArray(array);
      gl.disable(gl.STENCIL_TEST); gl.enable(gl.DEPTH_TEST); gl.enable(gl.CULL_FACE); gl.depthMask(false);
      gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      gl.uniform1f(u.opacity, state.enemyShade);
      kind('solid');
      draw(faint.solid);
      gl.uniform1f(u.opacity, 1); gl.depthMask(true); gl.disable(gl.BLEND);
    }
    if (shade) {
      if (!wall) wall = build(walls.VERTEX, walls.FRAGMENT);
      gl.useProgram(wall.program);
      gl.bindVertexArray(empty);
      gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.disable(gl.STENCIL_TEST);
      gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      const v = wall.uniforms;
      gl.uniform4f(v.proj, p.ax, p.bx, p.ay, p.by);
      gl.uniform3f(v.eye, ...eye); gl.uniform3f(v.right, ...right); gl.uniform3f(v.up, ...up); gl.uniform3f(v.ahead, ...forward);
      gl.uniform1f(v.shade, shade);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.disable(gl.BLEND);
    }
  }
  return { render };
}
// The context the renderer wants, or null where WebGL 2 is missing.
const createContext = (canvas) => canvas.getContext('webgl2', { alpha: false, antialias: true, depth: true, stencil: true });
if (typeof module !== 'undefined') module.exports = { createRenderer, createContext };
