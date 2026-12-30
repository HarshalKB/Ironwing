# IRONWING Flight Simulator

A free, open-source arcade flight simulator for Linux and Windows, written from scratch in C++ and OpenGL: every island, aircraft
and sound is made by code. Fly six aircraft through canyons and caves, hunt for crystals, fight drones, or battle friends on your network.

| | |
|---|---|
| ![X-77 Nova in a desert canyon](docs/canyon.jpg) | ![F-16 near a cave](docs/cave.jpg) |
| ![Drone attack from the F-22 cockpit](docs/drones.jpg) | ![Apache at dusk](docs/heli.jpg) |

## Build and run
On 64-bit Ubuntu or Debian (needs a graphics card with OpenGL 4.5):

```bash
sudo apt install g++ make libsdl2-2.0-0 libglew2.2 libgl1
make -j4
./run.sh
```

Options: `--fullscreen`, `--q 0..3` (graphics quality), `--w 1920 --h 1080`. To make a Windows version, see
[Windows and copies for friends](#windows-and-copies-for-friends). The Windows version is new and has had little testing: reports are welcome.

## Playing

Modes: island free roam, missions, drone attack and multiplayer battle. Aircraft: F-16, F-22, A-10, AH-64, UH-60 and the X-77 Nova.

Controls: W/S pitch, A/D roll, Q/E yaw, Shift/Ctrl or PgUp/PgDn throttle, Z full, C idle (collective on helicopters),
B air brake in flight and wheel brake on the ground, key above Tab + A/D sharp turn, J landing thrusters (jets: gentle or vertical landings and takeoffs), G gear, X flaps, V view, L landing helper (airport direction and glide path), M map, P/Esc pause, O mouse stick, Y flight assist,
K autopilot,
Space/left click cannon, F fire selected weapon, R change weapon, T change target, H HUD, RMB look, F11 fullscreen. Land and stop at any airbase to refuel, rearm and repair.
If the aircraft ends up on its back, Backspace flips it upright and Enter respawns at base.
Jets can also land on (and take off from) any reasonably flat ground: with the gear down, the HUD rates the ground ahead.

## Canyons and caves
Every island has a Grand Canyon (19 km), the narrow Serpent Gorge (12 km) and a wide Great Valley (13 km), with caves, rock arches
and rock towers on the way. M opens the map: orange lines are canyons, purple stretches are caves, a white ring marks the way in.
Down in a canyon the small radar zooms in and shows the bends ahead. Fly at about 300 to 350 knots and slow down before the bends.
Tight bends: hold B to slow down (400 to 250 knots in about 3 seconds), then hold the key above Tab (`) and steer with A or D. Side thrusters swing
the aircraft round while it holds its height; W and S still dive and climb. Let go and the wings come level. Slower is tighter: a 90 degree turn needs
about 180 m at 250 knots and 400 m at 400 knots. A side button of the mouse does the same. It works for helicopters too, but not in multiplayer battles.
Rock is solid, also overhead. Missions > Canyon run is a timed race from gate to gate through one of the canyons.

## Drone attack
Choose MODE: Drone attack. Five waves of armed drones hunt you as soon as you are in the air, and they shoot back and dodge.
Hold Tab and the aircraft turns toward the selected target by itself (T picks another); then aim at the yellow circle and fire.
Cannon shots and the laser bend onto a flying target near your sights. Press 8 for a zoomed scope, 8 again to close it.
Every aircraft starts with 50 homing missiles in this mode.
Turn hard to avoid their red shots. Hunter drones fire homing missiles: press U or the middle mouse button for flares.
Nothing can hurt you on the ground, and the next wave waits while you repair and rearm at an airbase.

## Credits and upgrades
Missions, beaten drone waves, crystals and discoveries earn credits. Spend them in the main menu under HANGAR: UPGRADES: engine, wings,
armor, weapon power, missiles, flares, energy core (X-77 Nova) and scanner, three levels each (300, 800 and 1600 credits).
Upgrades work on every aircraft and in every mode except multiplayer battles, which stay fair. Everything is kept in `progress.txt`
next to the game: delete that file to start again, or copy it to keep your progress when you move to a newer version.

## Exploring
In island free roam, 24 golden crystals are hidden in caves, under arches, along canyons and on mountain tops: fly through one to collect it.
Crystals within scanner range show on the screen, the radar and the map (M). Question marks on the map are caves, arches and the highest
peak: fly inside, under or over them to discover their names. Finding everything pays a bonus. In the menu, ISLAND: Last one goes back to the
same island with your finds kept; New makes a fresh island, and the old one is then forgotten.

## Missions
Canyon run, approach & landing, formation escort, aerial survey, search & rescue, cargo delivery, target practice, and four in the canyons:
- Canyon chase (jets): follow a courier drone down a canyon and shoot it down before it gets away.
- Drone nest: destroy four generators on a canyon floor while the drones they launch come after you.
- Crystal hunt: collect ten crystals along a canyon against the clock.
- Canyon rescue (helicopters): pick up two climbers, usually one of them inside a cave.

## X-77 Nova
A science-fiction jet with three powers that share one energy bar. Energy refills by itself when nothing is using it, and fast on the ground.
Space / left click: laser (bends slightly onto a target near the sights). N (hold): hyper boost. I: shield on or off; it turns hits into lost energy.
The shield only stops weapons, not crashes.

## Multiplayer battle
Menu: MODE > Multiplayer battle. One player hosts, the others pick the battle from the list (or type the host's address). Up to 12 players on the
same network, Windows and Linux together, on an island; free for all or two teams. Everyone needs the same version of the game.
U or middle click drops flares against homing missiles (10 carried), Tab shows the scores, Esc opens a menu without stopping the battle.
Everyone starts parked at an airbase. Nobody can be hurt or shoot while on the ground. Stop at an airbase to refuel, repair, rearm and refill flares. If friends cannot see the battle, the host's firewall must let UDP port 47800 in.

## Windows and copies for friends
`tools/package.sh windows linux` puts ready-to-run copies in `dist/`. Building for Windows needs the
Ubuntu package `g++-mingw-w64-x86-64-posix`. On Windows, messages go to `ironwing-log.txt` next to the game.

## Licence
MIT, see [LICENSE](LICENSE). Libraries, headers and the font have their own licences, listed in [THIRD-PARTY.md](THIRD-PARTY.md).
Aircraft names are used only to describe them; this project has no connection with their makers.
