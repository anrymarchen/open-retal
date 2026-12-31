# Secrets of the original

Things players were never told, found in the program's code. Kept for the diary article (owner, 2026-12-31): add
new ones here as they turn up. "Seen" means also checked in the running original; the rest is read from code.

## Flying
- **The two planes are not the same.** The F-29 has less drag with speed (5 against 6), a 4 % stronger air brake (159
  against 153), and its autopilot looks at the speed twice as often. In practice it is hardly felt: measured in the
  port, the F-29 is 0.1-0.2 s sooner at 600 kt and the top speed is the same. (flight.md)
- **The plane never touches the runway.** Its wheels stop 9 units above the ground. The game hides it by drawing the
  shadow 8 units up in the air, just under the wheels. Seen. (visible.c, 34AEh)
- **The way back leads to the middle of the map**, not to where you left it. (war-zone.md)

## Fighting
- **Rank is the difficulty.** The higher the pilot's rank, the more missiles an enemy carries (1 to 4), the farther
  launchers reach and the oftener enemies drop decoys. At the lowest rank they never do. (combat.md)
- **Damage is a throw of dice.** A hit switches random systems off. The first hit on a sound plane can never be the fatal one.
- **The plane mends itself.** Every 41 seconds, systems that were hit but not destroyed work again.
- **A broken display shows the computer's own memory.** Its noise is whatever lies in video memory. Seen.
- **Some targets never show on the radar**: the train, some vehicles, tanks and ships. Missile launchers stay hidden
  until they fire. (combat.md)

## The war
- **The war can be lost.** The share of missions done, with some luck, moves it each day; how it stands picks one of three last missions,
  and in Europe one of three closing pictures. (missions.md)

The original's mistakes have their own list, in missing-features.md.
