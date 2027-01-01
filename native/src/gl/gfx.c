// See gfx.h. The order of passes, the state and every number follow src/highres/renderer.js.
#include "gfx.h"
#include "../combat/combat.h"
#include "edges.h"
#include "glow.h"

#include <SDL3/SDL_opengl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../highres/highres.h"
#include "../highres/shared.h"
#include "../replaced.h"

// The samples a pixel the browser's canvas used on the PC the looks were tuned on.
enum { SAMPLES = 4 };
enum { GROUND = 11, SKY = 13 };

#define GL_FUNCTIONS(X) \
  X(void, ActiveTexture, (GLenum)) X(void, DrawBuffers, (GLsizei, const GLenum *)) X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) X(void, AttachShader, (GLuint, GLuint)) X(void, BindBuffer, (GLenum, GLuint)) \
  X(void, BindFramebuffer, (GLenum, GLuint)) X(void, BindRenderbuffer, (GLenum, GLuint)) X(void, BindTexture, (GLenum, GLuint)) \
  X(void, BindVertexArray, (GLuint)) X(void, BlendFunc, (GLenum, GLenum)) X(void, BlendEquation, (GLenum)) \
  X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
  X(void, BufferData, (GLenum, ptrdiff_t, const void *, GLenum)) X(GLenum, CheckFramebufferStatus, (GLenum)) \
  X(void, Clear, (GLbitfield)) X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) X(void, CompileShader, (GLuint)) \
  X(GLenum, GetError, (void)) X(GLuint, CreateProgram, (void)) X(GLuint, CreateShader, (GLenum)) X(void, DeleteShader, (GLuint)) \
  X(void, DeleteTextures, (GLsizei, const GLuint *)) X(void, DeleteFramebuffers, (GLsizei, const GLuint *)) \
  X(void, DeleteRenderbuffers, (GLsizei, const GLuint *)) X(void, DepthFunc, (GLenum)) X(void, DepthMask, (GLboolean)) \
  X(void, Disable, (GLenum)) X(void, DrawArrays, (GLenum, GLint, GLsizei)) X(void, Enable, (GLenum)) \
  X(void, EnableVertexAttribArray, (GLuint)) X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
  X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) X(void, FrontFace, (GLenum)) \
  X(void, GenBuffers, (GLsizei, GLuint *)) X(void, GenFramebuffers, (GLsizei, GLuint *)) \
  X(void, GenRenderbuffers, (GLsizei, GLuint *)) X(void, GenTextures, (GLsizei, GLuint *)) \
  X(void, GenVertexArrays, (GLsizei, GLuint *)) X(void, GenerateMipmap, (GLenum)) X(void, GetIntegerv, (GLenum, GLint *)) \
  X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *)) X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
  X(const GLubyte *, GetString, (GLenum)) X(GLint, GetUniformLocation, (GLuint, const char *)) X(void, LinkProgram, (GLuint)) \
  X(void, PixelStorei, (GLenum, GLint)) X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
  X(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
  X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) X(void, StencilFunc, (GLenum, GLint, GLuint)) \
  X(void, StencilMask, (GLuint)) X(void, StencilOp, (GLenum, GLenum, GLenum)) \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
  X(void, TexParameteri, (GLenum, GLenum, GLint)) X(void, Uniform1f, (GLint, GLfloat)) X(void, Uniform1i, (GLint, GLint)) \
  X(void, Uniform2f, (GLint, GLfloat, GLfloat)) X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) \
  X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
  X(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) X(void, UseProgram, (GLuint)) \
  X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
  X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

// A colour image to draw into: samples > 0 with depth and stencil, else a texture.
typedef struct { GLuint frame, colour, depth, texture; int w, h; } Target;

struct Gfx {
  SDL_GLContext context;
  bool es;
  char description[256];
#define DECLARE(ret, name, args) ret (APIENTRY *name) args;
  GL_FUNCTIONS(DECLARE)
#undef DECLARE
  GLuint background, plain, look_sky, look_world, shallows, cloud, wall, image;
  GLuint empty, array, buffer, puff_array, puff_buffer, puff_picture, overlay;
  int samples;
  double puff_half[2];
  Target world, resolved, whole; // the world with its samples, as one image, the finished picture
  Stream stream;
  float *sheets;
  int sheets_room;
  uint8_t pixels[SCREEN_PIXELS], rgba[SCREEN_PIXELS * 4];
  // Of the test options: the depths of the world as a texture.
  GLuint glow, edges, depth_frame, depth_texture;
  int depth_w, depth_h, scale; // scale: how much larger than shown the world is drawn
};

static const char IMAGE_VERTEX[] =
  "uniform vec4 rect; uniform vec2 part; out vec2 at;\n"
  "void main() {\n"
  "  vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
  "  at = p * part;\n"
  "  gl_Position = vec4(rect.xy + p * rect.zw, 0.0, 1.0);\n"
  "}\n";
static const char IMAGE_FRAGMENT[] =
  "precision highp float;\n"
  "uniform sampler2D picture; in vec2 at; out vec4 result;\n"
  "void main() { result = texture(picture, at); }\n";

static GLuint program(Gfx *g, const char *vertex, const char *fragment, char *error, size_t size) {
  const char *version = g->es ? "#version 300 es\n" : "#version 330 core\n";
  const GLuint out = g->CreateProgram();
  const GLenum types[2] = { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER };
  const char *const sources[2] = { vertex, fragment };
  for (int i = 0; i < 2; i++) {
    const char *both[2] = { version, sources[i] };
    const GLuint s = g->CreateShader(types[i]);
    g->ShaderSource(s, 2, both, NULL);
    g->CompileShader(s);
    g->AttachShader(out, s);
    g->DeleteShader(s);
  }
  g->LinkProgram(out);
  GLint ok = 0;
  g->GetProgramiv(out, GL_LINK_STATUS, &ok);
  if (ok) return out;
  char log[400] = "";
  g->GetProgramInfoLog(out, sizeof log, NULL, log);
  if (!*error) snprintf(error, size, "a shader did not build: %s", log);
  return 0;
}

static void texture_setup(Gfx *g, GLuint texture, GLint filter) {
  g->BindTexture(GL_TEXTURE_2D, texture);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static bool target(Gfx *g, Target *t, int w, int h, int samples) {
  if (t->frame && t->w == w && t->h == h) return true;
  if (t->frame) {
    g->DeleteFramebuffers(1, &t->frame);
    g->DeleteRenderbuffers(1, &t->colour);
    g->DeleteRenderbuffers(1, &t->depth);
    g->DeleteTextures(1, &t->texture);
  }
  memset(t, 0, sizeof *t);
  t->w = w;
  t->h = h;
  g->GenFramebuffers(1, &t->frame);
  g->BindFramebuffer(GL_FRAMEBUFFER, t->frame);
  if (samples) {
    g->GenRenderbuffers(1, &t->colour);
    g->BindRenderbuffer(GL_RENDERBUFFER, t->colour);
    g->RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGB8, w, h);
    g->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->colour);
    g->GenRenderbuffers(1, &t->depth);
    g->BindRenderbuffer(GL_RENDERBUFFER, t->depth);
    g->RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, w, h);
    g->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->depth);
  } else {
    g->GenTextures(1, &t->texture);
    texture_setup(g, t->texture, GL_NEAREST);
    g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    g->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
  }
  return g->CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static void attributes(Gfx *g, const int (*list)[2], int count, int stride) {
  for (int i = 0; i < count; i++) {
    g->EnableVertexAttribArray((GLuint)i);
    g->VertexAttribPointer((GLuint)i, list[i][0], GL_FLOAT, GL_FALSE, stride * 4, (const void *)(intptr_t)(list[i][1] * 4));
  }
}

static bool start(Gfx *g, char *error, size_t size) {
#define LOAD(ret, name, args) { const SDL_FunctionPointer f = SDL_GL_GetProcAddress("gl" #name); memcpy(&g->name, &f, sizeof f); } \
  if (!g->name) { snprintf(error, size, "OpenGL function gl%s is missing", #name); return false; }
  GL_FUNCTIONS(LOAD)
#undef LOAD
  GLint most = 0;
  g->GetIntegerv(GL_MAX_SAMPLES, &most);
  g->samples = most < SAMPLES ? most : SAMPLES;
  snprintf(g->description, sizeof g->description, "%s, %s, %d samples",
    (const char *)g->GetString(GL_RENDERER), (const char *)g->GetString(GL_VERSION), g->samples);
  g->background = program(g, BACKGROUND_VERTEX, BACKGROUND_FRAGMENT, error, size);
  g->plain = program(g, PLAIN_VERTEX, PLAIN_FRAGMENT, error, size);
  g->look_sky = program(g, LOOK_SKY_VERTEX, LOOK_SKY_FRAGMENT, error, size);
  g->look_world = program(g, LOOK_VERTEX, LOOK_FRAGMENT, error, size);
  g->shallows = program(g, SHALLOWS_VERTEX, SHALLOWS_FRAGMENT, error, size);
  g->cloud = program(g, CLOUD_VERTEX, CLOUD_FRAGMENT, error, size);
  g->wall = program(g, WALL_VERTEX, WALL_FRAGMENT, error, size);
  g->image = program(g, IMAGE_VERTEX, IMAGE_FRAGMENT, error, size);
  g->edges = program(g, EDGES_VERTEX, EDGES_FRAGMENT, error, size);
  g->glow = program(g, GLOW_VERTEX, GLOW_FRAGMENT, error, size);
  if (!g->background || !g->plain || !g->look_sky || !g->look_world || !g->shallows || !g->cloud || !g->wall || !g->image || !g->edges || !g->glow) return false;

  static const int VERTEX_LAYOUT[5][2] = { { 3, 0 }, { 3, 3 }, { 1, 6 }, { 2, 7 }, { 1, 9 } };
  static const int PUFF_LAYOUT[3][2] = { { 3, 0 }, { 2, 3 }, { 1, 5 } };
  g->GenVertexArrays(1, &g->empty);
  g->GenVertexArrays(1, &g->array);
  g->GenBuffers(1, &g->buffer);
  g->BindVertexArray(g->array);
  g->BindBuffer(GL_ARRAY_BUFFER, g->buffer);
  attributes(g, VERTEX_LAYOUT, 5, STRIDE);
  g->GenVertexArrays(1, &g->puff_array);
  g->GenBuffers(1, &g->puff_buffer);
  g->BindVertexArray(g->puff_array);
  g->BindBuffer(GL_ARRAY_BUFFER, g->puff_buffer);
  attributes(g, PUFF_LAYOUT, 3, 6);
  g->GenTextures(1, &g->overlay);
  texture_setup(g, g->overlay, GL_NEAREST);
  g->PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  g->PixelStorei(GL_PACK_ALIGNMENT, 1);
  return true;
}

Gfx *gfx_open(const char *title, int w, int h, SDL_WindowFlags flags, SDL_Window **window, char *error, size_t error_size) {
  *window = NULL;
  *error = 0;
  Gfx *g = calloc(1, sizeof *g);
  if (!g) { snprintf(error, error_size, "out of memory"); return NULL; }
  for (int attempt = 0; attempt < 2; attempt++) {
    g->es = attempt == 0;
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, g->es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, g->es ? 0 : 3);
    *window = SDL_CreateWindow(title, w, h, flags | SDL_WINDOW_OPENGL);
    if (*window) g->context = SDL_GL_CreateContext(*window);
    if (g->context) {
      *error = 0;
      if (start(g, error, error_size)) return g;
      SDL_GL_DestroyContext(g->context);
      g->context = NULL;
    } else snprintf(error, error_size, "%s", SDL_GetError());
    SDL_DestroyWindow(*window);
    *window = NULL;
  }
  free(g);
  SDL_GL_ResetAttributes();
  return NULL;
}

void gfx_close(Gfx *g) {
  if (!g) return;
  SDL_GL_DestroyContext(g->context);
  free(g->stream.v);
  free(g->sheets);
  free(g);
}

const char *gfx_describe(const Gfx *g) { return g->description; }

GfxArt gfx_art(Gfx *g, SDL_Surface *surface, int rows) {
  GfxArt art = { 0 };
  SDL_Surface *rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
  if (!rgba) return art;
  g->GenTextures(1, &art.texture);
  texture_setup(g, art.texture, GL_NEAREST);
  uint8_t *tight = malloc((size_t)rgba->w * (size_t)rgba->h * 4);
  if (tight) {
    const size_t row = (size_t)rgba->w * 4;
    for (int y = 0; y < rgba->h; y++) memcpy(tight + (size_t)y * row, (const uint8_t *)rgba->pixels + (size_t)y * (size_t)rgba->pitch, row);
    g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, tight);
    art.w = rgba->w; art.h = rgba->h; art.rows = rows < rgba->h ? rows : rgba->h;
    free(tight);
  }
  SDL_DestroySurface(rgba);
  return art;
}

// ---- uniforms -------------------------------------------------------------
static GLint at(Gfx *g, GLuint p, const char *name) { return g->GetUniformLocation(p, name); }
static void u1(Gfx *g, GLuint p, const char *name, double v) { g->Uniform1f(at(g, p, name), (float)v); }
static void u3(Gfx *g, GLuint p, const char *name, const double v[3]) { g->Uniform3f(at(g, p, name), (float)v[0], (float)v[1], (float)v[2]); }
static void u_proj(Gfx *g, GLuint p, Projection j) { g->Uniform4f(at(g, p, "proj"), (float)j.ax, (float)j.bx, (float)j.ay, (float)j.by); }
static void u_colour(Gfx *g, GLuint p, const char *name, const uint8_t c[3]) {
  g->Uniform3f(at(g, p, name), c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f);
}

// What the programs of a look need to know.
static void describe(Gfx *g, GLuint p, const Look *look, const View *view, const Palette *palette, double time) {
  double horizon[3], zenith[3], sun[3];
  static const double TOWARDS[3] = { 0.62, 0.74, 0.92 };
  for (int i = 0; i < 3; i++) {
    const double sky = palette->rgb[SKY][i] / 255.0;
    horizon[i] = look->own_sky ? look->horizon[i] : sky + (1 - sky) * 0.4;
    zenith[i] = look->own_sky ? look->zenith[i] : sky * TOWARDS[i];
  }
  sun_direction(look->sun, sun);
  u3(g, p, "eye", view->eye); u3(g, p, "sun", sun); u3(g, p, "sunColour", look->sun_colour); u3(g, p, "tint", look->tint);
  u3(g, p, "horizon", horizon); u3(g, p, "zenith", zenith);
  u1(g, p, "glow", look->glow); u1(g, p, "disc", look->disc); u1(g, p, "haze", look->haze); u1(g, p, "hazeLimit", look->haze_limit);
  u1(g, p, "light", look->light); u1(g, p, "textured", look->texture); u1(g, p, "wreckage", look->wreck); u1(g, p, "water", look->water);
  u1(g, p, "hazeClear", look->haze_clear); u1(g, p, "faithful", look->faithful); u1(g, p, "time", time);
}

static void draw(Gfx *g, Range r) { if (r.count) g->DrawArrays(GL_TRIANGLES, r.first, r.count); }

enum { KIND_FLAT, KIND_SOLID, KIND_SHADOWS, KIND_CLOUDS, KIND_BURSTS, KIND_CLUTTER };
static void kind(Gfx *g, const Look *look, const Fades *faded, int k) {
  if (!look) return;
  g->Uniform1i(at(g, g->look_world, "kind"), k);
  const float *by = k == KIND_CLUTTER ? faded->clutter : k == KIND_FLAT ? faded->flat
    : k == KIND_SOLID || k == KIND_SHADOWS ? faded->objects : faded->none;
  g->Uniform3f(at(g, g->look_world, "fade"), by[0], by[1], by[2]);
}

static void blend_on(Gfx *g) { g->Enable(GL_BLEND); g->BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }

static void resolve(Gfx *g) {
  g->BindFramebuffer(GL_READ_FRAMEBUFFER, g->world.frame);
  g->BindFramebuffer(GL_DRAW_FRAMEBUFFER, g->resolved.frame);
  g->BlitFramebuffer(0, 0, g->world.w, g->world.h, 0, 0, g->world.w, g->world.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  g->BindFramebuffer(GL_FRAMEBUFFER, g->world.frame);
}

// The outline picture of the cloud, made when soft clouds are first drawn.
static void make_puffs(Gfx *g, const ClassicData *data) {
  if (g->puff_picture) return;
  int model = -1;
  for (int i = 0; i < OBJECT_LEVELS; i++) if (data->cloud.levels[i].model >= 0) model = data->cloud.levels[i].model;
  if (model < 0) return;
  uint8_t *rgba = malloc(OUTLINE_SIZE * OUTLINE_SIZE * 4);
  if (!rgba) return;
  cloud_outline(&data->models[model], rgba, g->puff_half);
  g->GenTextures(1, &g->puff_picture);
  g->BindTexture(GL_TEXTURE_2D, g->puff_picture);
  g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, OUTLINE_SIZE, OUTLINE_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  g->GenerateMipmap(GL_TEXTURE_2D);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  free(rgba);
}

// The world, into g->world and then g->resolved.
// The depths of what has been drawn, copied from the samples into a texture.
static void copy_depths(Gfx *g) {
  const int w = g->world.w, h = g->world.h;
  if (g->depth_w != w || g->depth_h != h) {
    if (g->depth_frame) { g->DeleteFramebuffers(1, &g->depth_frame); g->DeleteTextures(1, &g->depth_texture); }
    g->GenTextures(1, &g->depth_texture);
    texture_setup(g, g->depth_texture, GL_NEAREST);
    g->TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
    g->GenFramebuffers(1, &g->depth_frame);
    g->BindFramebuffer(GL_FRAMEBUFFER, g->depth_frame);
    g->FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, g->depth_texture, 0);
    const GLenum none = GL_NONE; // depths only
    g->DrawBuffers(1, &none);
    g->depth_w = w;
    g->depth_h = h;
  }
  g->BindFramebuffer(GL_READ_FRAMEBUFFER, g->world.frame);
  g->BindFramebuffer(GL_DRAW_FRAMEBUFFER, g->depth_frame);
  g->BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
  g->BindFramebuffer(GL_FRAMEBUFFER, g->world.frame);
}

static void edges_pass(Gfx *g, const ClassicData *data, const Scene *scene, const GfxOptions *o, const View *view,
    Projection j, const Look *look) {
  resolve(g); // the colours under the shade
  copy_depths(g);
  const GLuint v = g->edges;
  g->UseProgram(v);
  g->BindVertexArray(g->empty);
  g->ActiveTexture(GL_TEXTURE1);
  g->BindTexture(GL_TEXTURE_2D, g->resolved.texture);
  g->ActiveTexture(GL_TEXTURE0);
  g->BindTexture(GL_TEXTURE_2D, g->depth_texture);
  g->Uniform1i(at(g, v, "colours"), 1);
  u_proj(g, v, j);
  u1(g, v, "nearPlane", j.near_plane);
  g->Uniform2f(at(g, v, "size"), (float)g->world.w, (float)g->world.h);
  u3(g, v, "eye", view->eye); u3(g, v, "right", view->right); u3(g, v, "up", view->up); u3(g, v, "ahead", view->forward);
  u1(g, v, "corners", o->corners); u1(g, v, "lines", o->edge_lines);
  // The clouds near enough to shade what is seen, each from the eye.
  float spots[EDGE_CLOUDS][4] = { { 0 } };
  float away[EDGE_CLOUDS];
  int count = 0;
  const Placement3 *place = &data->world.theatres[scene->theatre];
  // None under a low sun (the sunset ride): it lights the clouds from the side (owner, 2026-12-29).
  for (int i = 0; o->cloud_shadows && look->sun[1] > 20 && i < place->cloud_count; i++) {
    const double east = fmod(fmod(place->clouds[i][0] - scene->wind_west + 32768 - view->eye[0] + 32768, 65536) + 65536, 65536) - 32768;
    const double north = fmod(fmod(place->clouds[i][2] - scene->wind_south + 32768 - view->eye[2] + 32768, 65536) + 65536, 65536) - 32768;
    const float range = (float)hypot(east, north);
    if (range > 30000) continue;
    // The nearest ones when there are too many; each keeps its number, which gives it its shape.
    int at_spot = count;
    if (count < EDGE_CLOUDS) count++;
    else {
      at_spot = 0;
      for (int k = 1; k < EDGE_CLOUDS; k++) if (away[k] > away[at_spot]) at_spot = k;
      if (away[at_spot] <= range) continue;
    }
    away[at_spot] = range;
    spots[at_spot][0] = (float)east; spots[at_spot][1] = (float)north; spots[at_spot][2] = (float)-place->clouds[i][1];
    spots[at_spot][3] = (float)i;
  }
  g->Uniform1i(at(g, v, "count"), count);
  g->Uniform4fv(at(g, v, "spots"), EDGE_CLOUDS, &spots[0][0]);
  double sun[3];
  sun_direction(look->sun, sun);
  g->Uniform2f(at(g, v, "spread"), (float)data->cloud.size[0], (float)data->cloud.size[2]);
  g->Uniform2f(at(g, v, "fall"), (float)(-sun[0] / sun[1]), (float)(-sun[2] / sun[1]));
  g->Disable(GL_DEPTH_TEST); g->Disable(GL_CULL_FACE); g->Disable(GL_STENCIL_TEST);
  // The shade multiplies what is there; the highlight is laid over it.
  g->Enable(GL_BLEND);
  g->BlendFunc(GL_ZERO, GL_SRC_COLOR);
  u1(g, v, "shading", 1);
  g->DrawArrays(GL_TRIANGLES, 0, 3);
  blend_on(g);
  if (o->edge_lines) {
    u1(g, v, "shading", 0);
    g->DrawArrays(GL_TRIANGLES, 0, 3);
  }
}

static void render(Gfx *g, const ClassicData *data, const Scene *scene, const GfxOptions *o, int rows) {
  Look still;
  const Look *look = o->look >= 0 ? &LOOKS[o->look] : NULL;
  if (look && o->plain_water) { still = *look; still.water = 0; look = &still; }
  Scene state = *scene;
  // Outside the war zone an enhanced look shows the zone through its walls, all of it.
  const double shade = look ? wall_shade(state.eye.x, state.eye.z) : 0;
  if (shade) state.unlimited = true;
  VisibleLook own = { .own_shadows = look != NULL };
  if (look && look->shadow) {
    double sun[3];
    sun_direction(look->sun, sun);
    own.throws = true;
    own.sun_fall[0] = -sun[0] / sun[1];
    own.sun_fall[1] = -sun[2] / sun[1];
  }
  SceneOptions options = { .unlimited = state.unlimited, .looks = look != NULL, .rows = rows,
    .clutter_reach = look ? CLUTTER_REACH : 0, .line_pixel = look ? 320.0 * g->scale / g->world.w : 0 };
  Built built;
  scene_build(&built, data, &state, &options, &own, &g->stream);

  const GLuint sky = look ? g->look_sky : g->background, objects = look ? g->look_world : g->plain;
  const bool soften = o->shallows || o->ground;
  const Projection j = projection_of(rows);
  const View *view = &built.view;
  const Palette *palette = &data->palettes[state.theatre];
  g->BindFramebuffer(GL_FRAMEBUFFER, g->world.frame);
  g->BindVertexArray(g->array);
  g->BindBuffer(GL_ARRAY_BUFFER, g->buffer);
  g->BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(g->stream.n * sizeof(float)), g->stream.v, GL_STREAM_DRAW);

  g->Viewport(0, 0, g->world.w, g->world.h);
  g->Disable(GL_DEPTH_TEST); g->Disable(GL_CULL_FACE); g->Disable(GL_BLEND); g->Disable(GL_STENCIL_TEST);
  g->DepthMask(GL_TRUE); g->StencilMask(0xff);
  g->Clear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  g->UseProgram(sky);
  g->BindVertexArray(g->empty);
  u_proj(g, sky, j);
  u_colour(g, sky, "ground", palette->rgb[GROUND]);
  if (look) {
    describe(g, sky, look, view, palette, o->time);
    if (soften) u1(g, sky, "textured", 0); // laid on after the blur
    u3(g, sky, "right", view->right); u3(g, sky, "up", view->up); u3(g, sky, "ahead", view->forward);
  } else {
    const double vertical[3] = { view->right[1], view->up[1], view->forward[1] };
    u3(g, sky, "vertical", vertical);
    u_colour(g, sky, "sky", palette->rgb[SKY]);
  }
  g->DrawArrays(GL_TRIANGLES, 0, 3);

  g->UseProgram(objects);
  g->BindVertexArray(g->array);
  float turn[9]; // columns of the matrix whose rows are right, up and forward
  for (int i = 0; i < 3; i++) { turn[3 * i] = (float)view->right[i]; turn[3 * i + 1] = (float)view->up[i]; turn[3 * i + 2] = (float)view->forward[i]; }
  g->UniformMatrix3fv(at(g, objects, "turn"), 1, GL_FALSE, turn);
  u3(g, objects, "eye", view->eye);
  u_proj(g, objects, j);
  u1(g, objects, "nearPlane", j.near_plane);
  g->Uniform2f(at(g, objects, "view"), 320, (float)rows);
  u1(g, objects, "opacity", 1);
  Fades faded = fades_of(look && !state.unlimited ? RANGE + view->eye[1] : 0);
  if (state.classic_clutter) memset(faded.clutter, 0, sizeof faded.clutter);
  if (look) { describe(g, objects, look, view, palette, o->time); u1(g, objects, "thrown", 0); u_colour(g, objects, "ground", palette->rgb[GROUND]); }
  g->Enable(GL_CULL_FACE);
  g->FrontFace(GL_CW);
  if (look) {
    blend_on(g); // what fades is blended over what lies behind it
    kind(g, look, &faded, KIND_FLAT);
    if (soften) u1(g, objects, "textured", 0);
    // Marked, for the dots that lie under it.
    g->Enable(GL_STENCIL_TEST); g->StencilMask(0xff);
    g->StencilFunc(GL_ALWAYS, 1, 1); g->StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    draw(g, (Range){ built.clutter.count, built.flat.count - built.clutter.count });
    g->Disable(GL_STENCIL_TEST);
    if (soften) {
      g->Disable(GL_BLEND); g->Disable(GL_CULL_FACE);
      resolve(g); // the ground so far, to blur over itself
      const GLuint v = g->shallows;
      g->BindTexture(GL_TEXTURE_2D, g->resolved.texture);
      g->UseProgram(v);
      g->BindVertexArray(g->empty);
      u_proj(g, v, j);
      u3(g, v, "eye", view->eye); u3(g, v, "right", view->right); u3(g, v, "up", view->up); u3(g, v, "ahead", view->forward);
      u1(g, v, "focal", j.ax * g->world.w / 2);
      describe(g, v, look, view, palette, o->time);
      u1(g, v, "shallows", o->shallows ? 1 : 0); u1(g, v, "soil", o->ground ? 1 : 0);
      g->DrawArrays(GL_TRIANGLES, 0, 3);
      g->UseProgram(objects);
      g->BindVertexArray(g->array);
      g->Enable(GL_CULL_FACE);
      u1(g, objects, "textured", look->texture);
      blend_on(g);
    }
    // After the softening, which knows the ground by its colour and would paint over faint dots.
    kind(g, look, &faded, KIND_CLUTTER);
    g->Enable(GL_STENCIL_TEST); g->StencilFunc(GL_EQUAL, 0, 1); g->StencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    draw(g, built.clutter);
    g->Disable(GL_STENCIL_TEST);
    g->Clear(GL_STENCIL_BUFFER_BIT);
  } else draw(g, built.flat);
  g->Disable(GL_BLEND);
  if (look && o->tinted_shadows) { // the colours before any shadow, for the shadows to take
    resolve(g);
    g->ActiveTexture(GL_TEXTURE1);
    g->BindTexture(GL_TEXTURE_2D, g->resolved.texture);
    g->ActiveTexture(GL_TEXTURE0);
  }
  if (look) {
    g->Uniform1i(at(g, objects, "under"), 1);
    u1(g, objects, "tinted", o->tinted_shadows ? 1 : 0);
  }
  if (look && look->shadow) {
    // Objects thrown flat on the ground away from the sun, one layer per pixel.
    kind(g, look, &faded, KIND_SHADOWS);
    u1(g, objects, "thrown", 1); u1(g, objects, "opacity", look->shadow);
    g->Disable(GL_CULL_FACE); g->Enable(GL_STENCIL_TEST);
    blend_on(g);
    g->StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    if (o->shadows) {
      // Several faint shadows from slightly different suns: one layer per pixel in each, so
      // together they are as dark as the hard one and their edges spread with height.
      double sun[3];
      sun_direction(look->sun, sun);
      const double flat = hypot(sun[0], sun[2]);
      const double e1[3] = { sun[2] / flat, 0, -sun[0] / flat };
      const double e2[3] = { sun[1] * e1[2], sun[2] * e1[0] - sun[0] * e1[2], -sun[1] * e1[0] };
      u1(g, objects, "opacity", 1 - pow(1 - look->shadow, 1.0 / SOFT_PASSES));
      g->StencilMask(0x0f);
      for (int i = 0; i < SOFT_PASSES; i++) {
        const double a = i * 2 * 3.14159265358979323846 / SOFT_PASSES, r = i % 2 ? 0.45 : 1;
        double from[3];
        for (int k = 0; k < 3; k++) from[k] = sun[k] + SOFT_SPREAD * r * (cos(a) * e1[k] + sin(a) * e2[k]);
        u3(g, objects, "soft", from);
        g->StencilFunc(GL_NOTEQUAL, i + 1, 0x0f);
        u1(g, objects, "reach", 60); draw(g, built.air_casters);
        u1(g, objects, "reach", 1e9); draw(g, built.ground_casters);
      }
      g->Uniform3f(at(g, objects, "soft"), 0, 0, 0);
      g->StencilMask(0xff); g->Clear(GL_STENCIL_BUFFER_BIT);
    } else {
      g->StencilFunc(GL_NOTEQUAL, 1, 1); g->StencilMask(1);
      draw(g, built.casters);
    }
    g->StencilMask(0xff); g->Disable(GL_STENCIL_TEST); g->Disable(GL_BLEND); g->Enable(GL_CULL_FACE);
    u1(g, objects, "thrown", 0); u1(g, objects, "opacity", 1);
  }
  kind(g, look, &faded, KIND_SOLID);
  if (look) blend_on(g);
  g->Enable(GL_DEPTH_TEST);
  g->DepthFunc(GL_LEQUAL);
  draw(g, built.solid);
  if (look && (o->corners || o->edge_lines || o->cloud_shadows)) {
    edges_pass(g, data, &state, o, view, j, look);
    // Back to the world's things.
    g->UseProgram(objects);
    g->BindVertexArray(g->array);
    g->Enable(GL_CULL_FACE); g->Enable(GL_DEPTH_TEST);
  }
  kind(g, look, &faded, KIND_BURSTS);
  draw(g, built.bursts);

  // See-through: one layer per pixel for shadows and one for clouds, however many faces
  // overlap, as the original's every-other-pixel pattern does.
  blend_on(g);
  g->DepthMask(GL_FALSE);
  g->Enable(GL_STENCIL_TEST);
  g->StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
  u1(g, objects, "opacity", SEE_THROUGH);
  for (int i = 0; i < (look ? 1 : 2); i++) {
    const int bit = i + 1;
    kind(g, look, &faded, i ? KIND_CLOUDS : KIND_SHADOWS);
    u1(g, objects, "opacity", look && look->shadow && !i ? look->shadow : SEE_THROUGH);
    g->StencilFunc(GL_NOTEQUAL, bit, (GLuint)bit);
    g->StencilMask((GLuint)bit);
    draw(g, i ? built.clouds : built.shadows);
  }
  if (look) {
    // Clouds, faded in out of the distance.
    const double reach = state.unlimited ? 32768 : fmin(RANGE + view->eye[1] + 4096, 16383);
    const double size = data->cloud.size[0] > data->cloud.size[2] ? data->cloud.size[0] : data->cloud.size[2];
    float fade[3];
    cloud_fade(reach, size, fade);
    kind(g, look, &faded, KIND_CLOUDS);
    g->Uniform3f(at(g, objects, "fade"), fade[0], fade[1], fade[2]);
    u1(g, objects, "opacity", SEE_THROUGH);
    g->StencilFunc(GL_NOTEQUAL, 2, 2); g->StencilMask(2);
    if (!o->clouds) draw(g, built.clouds);
    else if (built.puff_count) {
      make_puffs(g, data);
      if (g->sheets_room < built.puff_count) {
        g->sheets_room = built.puff_count * 2;
        g->sheets = realloc(g->sheets, (size_t)g->sheets_room * SHEET_FLOATS * sizeof *g->sheets);
        if (!g->sheets) ort_fail("out of memory");
      }
      cloud_sheets((const double (*)[4])built.puffs, built.puff_count, g->puff_half, g->sheets);
      const GLuint v = g->cloud;
      g->UseProgram(v);
      describe(g, v, look, view, palette, o->time);
      g->UniformMatrix3fv(at(g, v, "turn"), 1, GL_FALSE, turn);
      u_proj(g, v, j);
      u1(g, v, "nearPlane", j.near_plane);
      g->Uniform3f(at(g, v, "fade"), fade[0], fade[1], fade[2]);
      g->Uniform2f(at(g, v, "extent"), (float)(2 * g->puff_half[0]), (float)(2 * g->puff_half[1]));
      g->BindTexture(GL_TEXTURE_2D, g->puff_picture);
      g->BindVertexArray(g->puff_array);
      g->BindBuffer(GL_ARRAY_BUFFER, g->puff_buffer);
      g->BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)((size_t)built.puff_count * SHEET_FLOATS * sizeof *g->sheets), g->sheets, GL_STREAM_DRAW);
      g->Disable(GL_STENCIL_TEST); g->Disable(GL_CULL_FACE); g->DepthMask(GL_FALSE);
      g->DrawArrays(GL_TRIANGLES, 0, built.puff_count * 6);
    }
  }
  g->DepthMask(GL_TRUE);
  g->StencilMask(0xff);
  if (state.enemy_fade > 0 && state.enemy_fade < 1) {
    // The enemy while it fades: built again on its own and blended over the picture.
    Scene ghosts = state;
    ghosts.ghosts = true;
    SceneOptions again = options;
    again.line_pixel = 320.0 * g->scale / g->world.w;
    again.clutter_reach = 0; // as the JavaScript; only the solid things are drawn
    Built faint;
    scene_build(&faint, data, &ghosts, &again, &own, &g->stream);
    g->BindBuffer(GL_ARRAY_BUFFER, g->buffer);
    g->BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(g->stream.n * sizeof(float)), g->stream.v, GL_STREAM_DRAW);
    g->UseProgram(objects);
    g->BindVertexArray(g->array);
    g->Disable(GL_STENCIL_TEST); g->Enable(GL_DEPTH_TEST); g->Enable(GL_CULL_FACE); g->DepthMask(GL_FALSE);
    blend_on(g);
    u1(g, objects, "opacity", 1 - state.enemy_fade);
    kind(g, look, &faded, KIND_SOLID);
    draw(g, faint.solid);
    u1(g, objects, "opacity", 1); g->DepthMask(GL_TRUE); g->Disable(GL_BLEND);
    scene_free(&faint);
  }
  if (shade) {
    const GLuint v = g->wall;
    g->UseProgram(v);
    g->BindVertexArray(g->empty);
    g->Disable(GL_DEPTH_TEST); g->Disable(GL_CULL_FACE); g->Disable(GL_STENCIL_TEST);
    blend_on(g);
    u_proj(g, v, j);
    u3(g, v, "eye", view->eye); u3(g, v, "right", view->right); u3(g, v, "up", view->up); u3(g, v, "ahead", view->forward);
    u1(g, v, "shade", shade);
    g->DrawArrays(GL_TRIANGLES, 0, 3);
  }
  const CombatState *fight = look && scene->combat ? scene->combat->s : NULL;
  if (fight && fight->decoy_count) {
    const GLuint v = g->glow;
    g->UseProgram(v);
    g->BindVertexArray(g->empty);
    g->Enable(GL_DEPTH_TEST); g->Disable(GL_CULL_FACE); g->Disable(GL_STENCIL_TEST); g->DepthMask(GL_FALSE);
    g->Enable(GL_BLEND); g->BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    g->UniformMatrix3fv(at(g, v, "turn"), 1, GL_FALSE, turn);
    u3(g, v, "eye", view->eye);
    u_proj(g, v, j);
    u1(g, v, "nearPlane", j.near_plane);
    u1(g, v, "radius", 30);
    for (int i = 0; i < fight->decoy_count; i++) {
      const Decoy *d = &fight->decoys[i];
      if (!d->flare) continue;
      double pos[3] = { d->x / 65536.0, d->y / 65536.0, d->z / 65536.0 };
      // The nearest of its places on a map that goes round, as for the model.
      for (int k = 0; k < 3; k += 2) pos[k] = view->eye[k] + remainder(pos[k] - view->eye[k], 65536);
      u3(g, v, "pos", pos);
      // It flickers, each in its own time.
      u1(g, v, "strength", 0.8 + 0.2 * sin(o->time * 37 + d->id) * sin(o->time * 23 + 2 * d->id));
      g->DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    g->DepthMask(GL_TRUE);
  }
  g->Disable(GL_BLEND); g->Disable(GL_STENCIL_TEST);
  resolve(g);
  scene_free(&built);
}

// An image in a rectangle of the finished picture; rows: how many of its rows from the top.
static void image(Gfx *g, GLuint texture, int x, int y, int w, int h, float part_v, bool upright) {
  g->BindTexture(GL_TEXTURE_2D, texture);
  const float W = (float)g->whole.w, H = (float)g->whole.h;
  // Uploaded pictures have their top row first; drawn ones their bottom row.
  const float left = 2 * (float)x / W - 1, top = 1 - 2 * (float)y / H, width = 2 * (float)w / W, height = 2 * (float)h / H;
  if (upright) g->Uniform4f(at(g, g->image, "rect"), left, top - height, width, height);
  else g->Uniform4f(at(g, g->image, "rect"), left, top, width, -height);
  g->Uniform2f(at(g, g->image, "part"), 1, part_v);
  g->DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// Adds so much to red, green and blue of all that is drawn in this place, or takes it away.
static void tint(Gfx *g, const int add[3], Placement p) {
  g->BlendFunc(GL_ONE, GL_ONE);
  for (int way = 1; way >= -1; way -= 2) {
    uint8_t by[4] = { 0 };
    for (int i = 0; i < 3; i++) by[i] = (uint8_t)SDL_clamp(way * add[i], 0, 255);
    if (!by[0] && !by[1] && !by[2]) continue;
    g->BlendEquation(way > 0 ? GL_FUNC_ADD : GL_FUNC_REVERSE_SUBTRACT);
    g->BindTexture(GL_TEXTURE_2D, g->overlay); // drawn already, and filled anew for each picture
    g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, by);
    image(g, g->overlay, p.x, p.y, p.w, p.h, 1, false);
  }
  g->BlendEquation(GL_FUNC_ADD);
}

// The panel's camera, drawn as the world is: the middle of a second world, into its display.
static void camera_picture(Gfx *g, const ClassicData *data, const Scene *look, const GfxOptions *o, Placement p) {
  const double kx = (double)g->world.w / SCREEN_W, ky = (double)g->world.h / WINDOW_ROWS, sx = p.w / (double)SCREEN_W, sy = p.h / (double)SCREEN_H;
  enum { X = 128, W = 64, H = 52, BELOW = (WINDOW_ROWS - H) / 2, BOTTOM = 198, AROUND = 16 }; // AROUND: for what looks at its neighbours
  g->Enable(GL_SCISSOR_TEST);
  g->Scissor((int)((X - AROUND) * kx), (int)((BELOW - AROUND) * ky), (int)((W + 2 * AROUND) * kx), (int)((H + 2 * AROUND) * ky));
  render(g, data, look, o, WINDOW_ROWS);
  g->Disable(GL_SCISSOR_TEST);
  g->BindFramebuffer(GL_READ_FRAMEBUFFER, g->resolved.frame);
  g->BindFramebuffer(GL_DRAW_FRAMEBUFFER, g->whole.frame);
  const int x = p.x + (int)(X * sx), y = g->whole.h - (p.y + (int)(BOTTOM * sy));
  g->BlitFramebuffer((int)(X * kx), (int)(BELOW * ky), (int)((X + W) * kx), (int)((BELOW + H) * ky), x, y, x + (int)(W * sx), y + (int)(H * sy),
    GL_COLOR_BUFFER_BIT, g->scale > 1 ? GL_LINEAR : GL_NEAREST);
}

static void to_whole(Gfx *g) {
  g->BindFramebuffer(GL_FRAMEBUFFER, g->whole.frame);
  g->Viewport(0, 0, g->whole.w, g->whole.h);
  g->Disable(GL_DEPTH_TEST); g->Disable(GL_CULL_FACE); g->Disable(GL_BLEND); g->Disable(GL_STENCIL_TEST);
  g->UseProgram(g->image);
  g->BindVertexArray(g->empty);
}

bool gfx_picture(Gfx *g, const ClassicData *data, const Scene *scene, const GfxOptions *o, const GfxArt *art, int w, int h) {
  if (w < 1 || h < 1) return true;
  const Placement p = place_picture(w, h);
  const bool shaded = !o->flat && (o->look >= 0 || o->full);
  const bool open = scene->external || scene->bare; // no HUD, no panel
  const int rows = picture_rows(scene), tall = rows * p.h / SCREEN_H, panel_top = PANEL_TOP * p.h / SCREEN_H;
  Scene look;
  const bool camera = shaded && camera_shown(scene, &look);
  if (shaded) {
    g->scale = o->smooth && o->full ? 2 : 1;
    const int ww = (o->full ? p.w : SCREEN_W) * g->scale, wh = (o->full ? tall : rows) * g->scale;
    if (!target(g, &g->world, ww, wh, g->samples) || !target(g, &g->resolved, ww, wh, 0)) return false;
    render(g, data, scene, o, rows);
    // The HUD and the panel alone, over the world.
    memset(g->pixels, 255, sizeof g->pixels);
    if (scene->ejected) picture_eject(data, scene, g->pixels);
    else if (scene->bare && !scene->external) picture_side(data, scene, g->pixels);
    else if (!open) {
      picture_hud(data, scene, g->pixels);
      Scene panel = *scene;
      panel.camera_apart = true;
      picture_panel(data, &panel, g->pixels);
    }
    picture_hint(data, scene, g->pixels);
  } else if (o->flat) memcpy(g->pixels, o->flat, SCREEN_PIXELS);
  else picture_render(data, scene, g->pixels);

  const Palette *palette = o->flat && o->flat_palette ? o->flat_palette : &data->palettes[scene->theatre];
  const bool replaced = art && art->texture && !scene->ejected && !open && !o->flat;
  for (int i = 0; i < SCREEN_PIXELS; i++) {
    const bool clear = (shaded && g->pixels[i] == 255) || (replaced && replaced_shows_art(g->pixels, data->cockpit.px, i));
    const uint8_t *c = palette->rgb[g->pixels[i] & 15];
    uint8_t *out = g->rgba + 4 * i;
    out[0] = clear ? 0 : c[0]; out[1] = clear ? 0 : c[1]; out[2] = clear ? 0 : c[2]; out[3] = clear ? 0 : 255;
  }
  if (!target(g, &g->whole, w, h, 0)) return false;
  to_whole(g);
  g->ClearColor(0, 0, 0, 1);
  g->Clear(GL_COLOR_BUFFER_BIT);
  if (shaded) {
    // Twice as large and shrunk by half: each pixel shown is the middle of four.
    g->BindTexture(GL_TEXTURE_2D, g->resolved.texture);
    const GLint filter = g->scale > 1 ? GL_LINEAR : GL_NEAREST;
    g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    image(g, g->resolved.texture, p.x, p.y, p.w, tall, 1, true);
    g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  blend_on(g);
  if (replaced) image(g, art->texture, p.x, p.y + panel_top, p.w, p.h - panel_top, (float)art->rows / (float)art->h, false);
  if (camera) {
    camera_picture(g, data, &look, o, p);
    to_whole(g);
    blend_on(g);
  }
  g->BindTexture(GL_TEXTURE_2D, g->overlay);
  g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCREEN_W, SCREEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, g->rgba);
  image(g, g->overlay, p.x, p.y, p.w, p.h, 1, false);
  tint(g, o->tint, p);
  g->Disable(GL_BLEND);
  return true;
}

bool gfx_present(Gfx *g, SDL_Window *window) {
  g->BindFramebuffer(GL_READ_FRAMEBUFFER, g->whole.frame);
  g->BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  g->BlitFramebuffer(0, 0, g->whole.w, g->whole.h, 0, 0, g->whole.w, g->whole.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  const GLenum error = g->GetError();
  if (error != GL_NO_ERROR) return SDL_SetError("OpenGL error 0x%x", (unsigned)error);
  return SDL_GL_SwapWindow(window);
}

bool gfx_read(Gfx *g, uint8_t *rgba) {
  const size_t row = (size_t)g->whole.w * 4;
  uint8_t *up = malloc(row * (size_t)g->whole.h);
  if (!up) return false;
  g->BindFramebuffer(GL_FRAMEBUFFER, g->whole.frame);
  g->ReadPixels(0, 0, g->whole.w, g->whole.h, GL_RGBA, GL_UNSIGNED_BYTE, up);
  for (int y = 0; y < g->whole.h; y++) memcpy(rgba + (size_t)y * row, up + (size_t)(g->whole.h - 1 - y) * row, row);
  for (size_t i = 3; i < row * (size_t)g->whole.h; i += 4) rgba[i] = 255;
  free(up);
  return true;
}
