// The launcher's settings: defaults of each look, saving, and what a picture is drawn with.
#include <string.h>

#include "check.h"
#include "launcher/settings.h"

#define CHECK(c) do { if (!(c)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
  Settings s, t;
  settings_defaults(&s);
  LookSettings l = settings_look(&s, settings_picture(&s));
  CHECK(settings_picture(&s) == 5); // Enhanced+, its scenery at random
  s.value[SET_LOOK] = LOOK_ORIGINAL;
  l = settings_look(&s, settings_picture(&s));
  CHECK(settings_picture(&s) == 0 && !l.full && !l.plane_shadows && l.turn == 40);
  CHECK(!l.gear && settings_look(&s, 1).gear && settings_look(&s, 3).gear); // the original's gear does not move
  CHECK(l.clutter && settings_look(&s, 1).clutter && settings_look(&s, 3).clutter && !s.value[SET_SCATTER]);
  l = settings_look(&s, 1);
  CHECK(l.full && l.unlimited && !l.shadows && l.shallows && !l.ground && l.clouds && l.cloud_shadows == -1 && !l.edges);
  l = settings_look(&s, 3);
  CHECK(l.full && l.unlimited && l.shadows && l.shallows && l.ground && l.clouds && !l.edges);
  s.value[SET_LOOK] = LOOK_PLUS;
  CHECK(settings_picture(&s) == 5);
  s.value[SET_SCENERY] = 2;
  s.value[SET_PLUS + ADV_FULL] = 0;
  s.value[SET_ENHANCED + ADV_EDGES] = 1;
  CHECK(settings_picture(&s) == 2 && !settings_look(&s, 2).full);

  char text[1024];
  CHECK(settings_save(&s, text, sizeof text) == strlen(text));
  settings_restore(&t, text);
  CHECK(!memcmp(&s, &t, sizeof s));
  settings_reset_look(&t, LOOK_PLUS);
  CHECK(t.value[SET_PLUS + ADV_FULL] && !t.value[SET_SCENERY] && t.value[SET_ENHANCED + ADV_EDGES] && t.value[SET_LOOK] == LOOK_PLUS);
  settings_restore(&t, "look 9\nscenery -1\nturn x\nnonsense\ngod 1\nammo 1\nunlock-missions 1\nzulu-ammo 1\nphase 3\nhints 1");
  CHECK(t.value[SET_LOOK] == LOOK_PLUS && !t.value[SET_SCENERY] && !t.value[SET_TURN] && !t.value[SET_GOD] && !t.value[SET_AMMO] && !t.value[SET_UNLOCK] && t.value[SET_ZULU_AMMO]); // off at every start, but Zulu Alert's own ammunition is no extra
  CHECK(t.value[SET_PHASE] == 3 && t.value[SET_HINTS] == 1);
  CHECK(t.value[SET_DAMAGE] == 1 && t.value[SET_MODEL] == 1); // on unless turned off (owner); 0.7.5 wrote "flight-model 0" for everybody
  settings_restore(&t, "flight-all-planes 0\nadvanced-flight 1\nplane-damage 0"); // 0.7.6 had the first: it says nothing any more
  CHECK(t.value[SET_MODEL] == 1 && !t.value[SET_DAMAGE]);
  // Ours in the original picture, off unless asked for; the water of Enhanced, and of that alone.
  settings_defaults(&t);
  CHECK(!settings_look(&t, 0).unlimited && settings_look(&t, 1).water && settings_look(&t, 3).water);
  t.value[SET_ORIGINAL_FAR] = 1, t.value[SET_ENHANCED_WATER] = 0;
  CHECK(!settings_look(&t, 0).unlimited && !settings_look(&t, 1).water && settings_look(&t, 3).water);
  t.value[SET_VANILLA] = 0;
  CHECK(settings_look(&t, 0).unlimited);
  settings_reset_look(&t, LOOK_ORIGINAL);
  settings_reset_look(&t, LOOK_ENHANCED);
  CHECK(!t.value[SET_ORIGINAL_FAR] && t.value[SET_ENHANCED_WATER]);
  // The original picture, vanilla: nothing of ours counts, and every choice is kept.
  settings_restore(&t, "look 0\nflight-model 0\nhints 1\nzulu-random 1\noriginal.resolution 1\noriginal.clutter 0\nvolume.all 50");
  CHECK(!settings_value(&t, SET_MODEL) && !settings_value(&t, SET_HINTS) && !settings_value(&t, SET_SCATTER));
  CHECK(settings_value(&t, SET_ORIGINAL_FLIGHT) == 1 && settings_value(&t, SET_VOLUME_ALL) == 50 && t.value[SET_MODEL] == 1);
  CHECK(t.value[SET_VIEW_SOUND] == 1 && settings_value(&t, SET_VIEW_SOUND) == 0); // muted, but never in the 1991 game
  CHECK(!settings_look(&t, 0).full && settings_look(&t, 0).clutter == 1 && settings_look(&t, 1).full);
  t.value[SET_VANILLA] = 0;
  CHECK(settings_value(&t, SET_MODEL) == 1 && settings_look(&t, 0).full && !settings_look(&t, 0).clutter);
  t.value[SET_VANILLA] = 1, t.value[SET_LOOK] = LOOK_PLUS;
  CHECK(settings_value(&t, SET_MODEL) == 1); // the other pictures are not touched by it
  settings_defaults(&t);
  CHECK(t.value[SET_VANILLA] && !t.value[SET_GROUND] && t.value[SET_BLACK]);
  settings_restore(&t, "volume.engine 40\nvolume.all 500\nmusic 3");
  CHECK(t.value[SET_VOLUME_SOUND + 2] == 40 && t.value[SET_VOLUME_ALL] == 100 && t.value[SET_MUSIC] == DEVICE_ADLIB);
  CHECK(t.value[SET_LAST_SOUND] == 100);
  // From the command line, where the extras may be set too.
  CHECK(settings_set(&t, "unlock-missions", "1") && t.value[SET_UNLOCK] == 1 && settings_set(&t, "phase", "7") && t.value[SET_PHASE] == 7);
  CHECK(!settings_set(&t, "phase", "8") && !settings_set(&t, "phase", "-1") && !settings_set(&t, "phase", "x") && !settings_set(&t, "phases", "1") && t.value[SET_PHASE] == 7);
  return failures != 0;
}
