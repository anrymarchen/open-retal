#include "roland.h"
#include <SDL3/SDL.h>

void roland_advise(const RolandFiles *f, RolandModel model, char *missing, size_t room) {
  static const char *const NAME[ROLAND_MODELS] = { "MT-32", "CM-32L" }, *const FILES[ROLAND_MODELS] = { "MT32", "CM32L" };
  const RolandModel other = model == ROLAND_MT32 ? ROLAND_CM32L : ROLAND_MT32;
  const bool control = f->control[model], pcm = f->pcm[model], others = f->control[other] || f->pcm[other];
  const char *const own = FILES[model];
  missing[0] = 0;
  if (control && pcm) return;
  if (control || pcm) SDL_snprintf(missing, room, "One file is missing: %s_%s.ROM.%s%s%s\nPut it in the mt32 folder. Until then Sound Blaster plays.",
    own, control ? "PCM" : "CONTROL", others ? "\nAnother file there is for the " : "", others ? NAME[other] : "", others ? ", which does not fit." : "");
  else if (others) SDL_snprintf(missing, room, "The files in the mt32 folder are for the %s, not the %s.\n%s%s%sdd these two files:\n%s_CONTROL.ROM and %s_PCM.ROM.\nUntil then Sound Blaster plays.",
    NAME[other], NAME[model], f->control[other] && f->pcm[other] ? "Choose " : "", f->control[other] && f->pcm[other] ? NAME[other] : "",
    f->control[other] && f->pcm[other] ? " above, or a" : "A", own, own);
  else SDL_snprintf(missing, room, "Two files are missing: %s_CONTROL.ROM and %s_PCM.ROM.\nPut them in the mt32 folder. Until then Sound Blaster plays.", own, own);
}

#ifdef ORT_MT32
#include <stdarg.h>
#include <mt32emu/mt32emu.h>

enum { LONGEST = 512 }; // bytes of MIDI held until the next sound is asked for
struct Roland {
  mt32emu_context synth;
  uint8_t waiting[LONGEST];
  uint32_t count;
};

typedef struct { void *data; size_t size; int worth; } Rom;
typedef struct { Rom control[ROLAND_MODELS], pcm[ROLAND_MODELS]; } Roms;

static void keep(Rom *to, void *data, size_t size, int worth) {
  if (worth <= to->worth) { SDL_free(data); return; }
  SDL_free(to->data);
  *to = (Rom){ data, size, worth };
}

static void drop(Roms *r) { for (int i = 0; i < ROLAND_MODELS; i++) { SDL_free(r->control[i].data); SDL_free(r->pcm[i].data); } }

// Known by what is in them, not by name.
static Roms find(const char *folder) {
  enum { SMALLEST = 65536, LARGEST = 1048576 };
  Roms out = { 0 };
  int count = 0;
  char **names = SDL_GlobDirectory(folder, NULL, 0, &count);
  for (int i = 0; names && i < count; i++) {
    char path[1200];
    SDL_PathInfo info;
    size_t size = 0;
    if (SDL_snprintf(path, sizeof path, "%s/%s", folder, names[i]) >= (int)sizeof path || !SDL_GetPathInfo(path, &info)
        || info.type != SDL_PATHTYPE_FILE || info.size < SMALLEST || info.size > LARGEST) continue;
    void *data = SDL_LoadFile(path, &size);
    mt32emu_rom_info rom = { 0 };
    if (!data || mt32emu_identify_rom_data(&rom, data, size, NULL) != MT32EMU_RC_OK) { SDL_free(data); continue; }
    const char *control = rom.control_rom_id, *pcm = rom.pcm_rom_id;
    if (control) keep(&out.control[SDL_strstr(control, "mt32") ? ROLAND_MT32 : ROLAND_CM32L], data, size, SDL_strstr(control, "1_07") || SDL_strstr(control, "1_02") ? 2 : 1); // the last of their kind
    else if (pcm && size == LARGEST) keep(&out.pcm[ROLAND_CM32L], data, size, 1);
    else if (pcm && size == LARGEST / 2) keep(&out.pcm[ROLAND_MT32], data, size, 1);
    else SDL_free(data);
  }
  SDL_free(names);
  return out;
}

bool roland_ready(const char *folder, RolandModel model, char *missing, size_t room) {
  Roms r = find(folder);
  RolandFiles files;
  for (int i = 0; i < ROLAND_MODELS; i++) files.control[i] = r.control[i].data, files.pcm[i] = r.pcm[i].data;
  drop(&r);
  roland_advise(&files, model, missing, room);
  return files.control[model] && files.pcm[model];
}

// Munt's notes are not for the player: the driver opens a drum message every tick, mostly with no drum in it.
static mt32emu_report_handler_version MT32EMU_C_CALL quiet_version(mt32emu_report_handler_i i) { (void)i; return MT32EMU_REPORT_HANDLER_VERSION_0; }
static void MT32EMU_C_CALL quiet_note(void *context, const char *format, va_list list) { (void)context, (void)format, (void)list; }

Roland *roland_open(const char *folder, RolandModel model, int rate) {
  Roms r = find(folder);
  Roland *roland = r.control[model].data && r.pcm[model].data ? SDL_calloc(1, sizeof *roland) : NULL;
  if (roland) {
    static const mt32emu_report_handler_i_v0 HANDLER = { .getVersionID = quiet_version, .printDebug = quiet_note };
    const mt32emu_report_handler_i quiet = { .v0 = &HANDLER };
    roland->synth = mt32emu_create_context(quiet, NULL);
    mt32emu_add_rom_data(roland->synth, r.control[model].data, r.control[model].size, NULL);
    mt32emu_add_rom_data(roland->synth, r.pcm[model].data, r.pcm[model].size, NULL);
    mt32emu_set_stereo_output_samplerate(roland->synth, rate);
    if (mt32emu_open_synth(roland->synth) != MT32EMU_RC_OK) {
      SDL_Log("The MT-32 could not be started.");
      mt32emu_free_context(roland->synth);
      SDL_free(roland);
      roland = NULL;
    }
  }
  drop(&r); // the emulator has copies
  return roland;
}

void roland_close(Roland *roland) {
  if (!roland) return;
  mt32emu_close_synth(roland->synth);
  mt32emu_free_context(roland->synth);
  SDL_free(roland);
}

static void hand_over(Roland *r) {
  if (r->count) mt32emu_parse_stream(r->synth, r->waiting, r->count);
  r->count = 0;
}

void roland_byte(void *roland, uint8_t midi) {
  Roland *r = roland;
  r->waiting[r->count++] = midi;
  if (r->count == LONGEST) hand_over(r);
}

void roland_render(Roland *roland, float *stereo, int frames) {
  if (!roland->count && !mt32emu_is_active(roland->synth)) { SDL_memset(stereo, 0, (size_t)frames * 2 * sizeof *stereo); return; } // in flight: no work
  hand_over(roland);
  mt32emu_render_float(roland->synth, stereo, (mt32emu_bit32u)frames);
}

#else // built without Munt
bool roland_ready(const char *folder, RolandModel model, char *missing, size_t room) {
  (void)folder, (void)model;
  SDL_snprintf(missing, room, "This copy of the game was built without MT-32.\nSound Blaster plays instead.");
  return false;
}
Roland *roland_open(const char *folder, RolandModel model, int rate) { (void)folder, (void)model, (void)rate; return NULL; }
void roland_close(Roland *roland) { (void)roland; }
void roland_byte(void *roland, uint8_t midi) { (void)roland, (void)midi; }
void roland_render(Roland *roland, float *stereo, int frames) { (void)roland, (void)stereo, (void)frames; }
#endif
