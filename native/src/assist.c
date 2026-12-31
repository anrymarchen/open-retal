#include "assist.h"

enum { SAFE_ALTITUDE = 200 }; // high enough to pull away from the ground

void assist_flight(FlightState *now, const FlightState *before) {
  if (!now->ending || now->reason == REASON_NUKED) return;
  if (now->reason >= REASON_BANK && now->reason <= REASON_OVERSPEED) { // on a runway, only not well
    if (now->reason == REASON_PITCH) now->pitch = 0;
    now->devices = (now->devices & 0xff) | 0x0200; // the gear down and whole
    now->bank = now->groundBank = 0;
    now->auto_ |= 0x10; // landed
    now->ending = 0;
    now->reason = REASON_NONE;
    return;
  }
  *now = *before;
  now->ending = 0;
  now->reason = REASON_NONE;
  if (now->alt < SAFE_ALTITUDE) { now->alt = SAFE_ALTITUDE; now->altFrac = 0; }
  now->pitch = now->bank = 0;
  now->air = (FlightAir){ 0 }; // no speed downwards is left
}

void assist_fight(CombatState *s, bool god, bool ammo) {
  if (god) {
    s->damage = s->broken = s->fire_lamps = 0;
    s->gutted = s->crashed = false; // not nuked: the war is lost, whatever the plane stands
    if (s->warning == WARN_EJECT || s->warning == WARN_STRUCTURE) s->warning = WARN_NONE;
  }
  if (ammo) {
    for (int i = 0; i < 9; i++) s->stores[i] = LOAD_STORES;
    s->cannon = LOAD_CANNON;
    s->chaff = LOAD_CHAFF;
    s->flare = LOAD_FLARE;
  }
}
