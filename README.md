# Magneto

Lift, move and crush vehicles in GTA VI story mode. Hold a car in your
crosshair, throw it down the road or send two freight trains at it. Group
mode lifts nearby vehicles together. Ped mode targets individual NPCs.
Pull in aircraft or boats and lift NPCs out of occupied vehicles.

**Version 0.2.15 · Windows x64 · GTA VI 1.0.2.1 · ViceHook 0.27.1**

[Download Magneto 0.2.15 for Windows](https://github.com/s14t3r/Magneto/releases/download/v0.2.15/Magneto-v0.2.15-win64.zip)

## Install

1. Set up [ViceHook](https://github.com/0x000NULL/vicehook) with ViceLua enabled.
2. Download **Magneto-v0.2.15-win64.zip** from [Releases](https://github.com/s14t3r/Magneto/releases/latest), or build it from source.
   Extract it into the game root so its `mods` folder merges with yours.
   Back up any edits to `ped_effects.ini` before updating.
3. Launch story mode. If the game is already running, **Insert** reloads
   all ViceHook plugins. Release any held targets first.

```text
mods/
├── MagnetoPress.asi
└── scripts/
    └── magneto/
        ├── main.lua
        ├── manifest.ini
        ├── ped_effects.ini
        └── licenses/
```

Update both the Lua script and MagnetoPress.asi for seat targeting and train launches.
Turn Magneto back on after the script reloads. The source ZIP on
GitHub requires a build. Magneto starts switched off in vehicle mode.
To uninstall, drop any held targets, exit the game, remove
`mods/MagnetoPress.asi` and move `mods/scripts/magneto` outside the game.
Keep `store.json` if you want to restore your settings later.

## Controls

Draw a pistol and toggle Magneto on. Aim at a vehicle within 65 m, wait
for it to rise, then hold the crush button. Release crush to keep it
hovering. Release aim to drop it.

| Action | PlayStation | Xbox |
| --- | --- | --- |
| Toggle Magneto | L1 + D-pad Left | LB + D-pad Left |
| Open or close settings | L1 + D-pad Up | LB + D-pad Up |
| Switch between vehicles and pedestrians | L1 + D-pad Down | LB + D-pad Down |
| Toggle group mode | L1 + Triangle | LB + Y |
| Lift and hold | Hold L2 | Hold LT |
| Crush while aiming | Hold R1 | Hold RB |
| Throw one vehicle | L2 + tap R2 | LT + tap RT |
| Call two trains | L2 + tap D-pad Down | LT + tap D-pad Down |

**Keyboard and mouse** — Toggle with **F18**. Hold the right mouse button
to lift and add the middle mouse button to crush.

### Pull someone from a vehicle

With **Group** off, draw a pistol, switch to **Ped** with **L1 / LB +
D-pad Down** and release those buttons. Hold **L2 / LT** on an occupied
car, helicopter or boat within 65 m. Aim at the seat you want. When the
ray hits the vehicle, the plugin looks for the eligible occupant closest
to your aim. Keep holding aim through the exit and lift. Release to cancel.
An exit that takes more than 2.5 seconds times out. The game can refuse
an exit. Players, mission characters, animals and your vehicle are excluded.

### Grab a plane, helicopter or boat

1. Turn on Magneto with **L1 / LB + D-pad Left**. Use single vehicle mode
   with **Group** and **Ped** off. Draw a pistol.
2. Hold **L2 / LT** and aim at the aircraft or boat.
   Keep the crosshair close to the body. Aim assist checks within
   3.5 degrees of the crosshair and needs a clear line of sight.
3. When the lock message appears, keep holding aim. Watch the distance
   decrease as the craft approaches a point about 50 m ahead of you.
   With **Follow crosshair** off, that point stays where you first aimed.
4. Once the normal controls appear, hold **R1 / RB** to crush or tap
   **R2 / RT** to throw. Release aim at any time to drop the craft.

For a plane 1.3 km away, allow about six seconds while holding aim. If the
plane ignores the first pull, Magneto moves the same vehicle toward you in
small steps. If the game blocks movement, release aim and try again.

Magneto checks loaded planes and helicopters up to 2.5 km away and boats
up to 500 m away. Scenery, contrails and mission vehicles cannot be grabbed.
The normal vehicle range stays at 65 m.

### Crush a car between two trains

1. Stand at least 6 m from a car in an open area. Switch on Magneto with
   **L1 / LB + D-pad Left**. Leave Group and Ped modes off.
2. Hold **L2 / LT** until the car lifts and settles. Tap **D-pad Down**
   once without holding L1 / LB. Keep aiming steadily for about four seconds.
3. Two trains approach from opposite sides at a requested 300 mph each.
   The game controls actual speed. A miss or weak hit can trigger up
   to five more strikes. The trains take turns bracing the car as it is
   driven against their noses, then close on its centre for half a second.
   Release aim to cancel. There is a four-second cooldown.

**Train contacts 2/2** means the game registered hits on both sides. **Noses touched**
also confirms that the game registered the trains touching each other at
the car's centre. Some vehicles keep a gap between the trains even when
both hit. After both trains hit the target, the final squeeze can also
shatter the front side windows and knock both front doors off.
The mod leaves body health to the collision simulation. Search
`mods/ViceHook.log` for `rail nose contacts` to see approach speeds in m/s,
retries, requested car impulses, the gap, body health and deformation.

The aim point stays fixed during the approach. Off-track locomotives can
ignore speed commands, so two invisible Hauler trucks act as moving
collision bodies behind the train noses during the final approach. They
launch toward opposite panels at the same requested speed as an R2 throw.
If a strike misses or produces little deformation or health loss, the
impact bodies line up for one short second pass. Its run-up adjusts to
the frame rate. Hover corrections pause briefly to let the collision
settle. A large rebound still brings the tether back immediately.
The plugin removes the trucks before the locomotives squeeze the car. If only
two vehicle slots are free, the locomotives run on their own.

In `mods/ViceHook.log`, `Hauler pass` shows reported speeds, measured
movement, direct contacts and the resulting deformation. `rail nose contacts` records the
locomotives separately. A contact alone does not guarantee a dent. Check
the before and after deformation values for the held car.

### Modes and settings

- **Vehicle** — Pressure builds over eight seconds. Set **Max deformation**
  from 1 to 64 (default 48). When you stop crushing, the car's deformation
  scale returns to 1. Dents remain. The vehicle's collision model determines
  how much it bends.
- **Throw** — Let the car settle, then tap **R2 / RT** while holding aim.
  The mod requests 300 mph. The game controls actual speed and damage.
- **Group** — Lift up to 32 vehicles. Set the pickup radius from 15 to 60 m
  (default 35 m). Hold crush to drive them together in pairs. An extra
  vehicle joins a nearby pair. Your own vehicle, mission vehicles, trains
  and attached vehicles are excluded.
- **Ped** — Toggle with **L1 / LB + D-pad Down**, then release those buttons.
  Hold **L2 / LT** on an NPC or an occupied seat. After the lift, keep holding
  aim and **R1 / RB** until pressure reaches 100% (about four seconds).
  Each pressure stage requests a wound effect and an attached blood hit. Stages
  4 and 6 request left and right leg cuts while the NPC is alive. At full
  pressure, the ped goes limp and the plugin tries up to two arm cuts. Final
  damage follows 700 ms later. Blood pools are requested for successful leg
  cuts and are denser after landing. The game can reject particle requests;
  check the `ped finish` count in `mods/ViceHook.log`. Players, mission
  characters are excluded. Release aim after a finish.

Single targets follow the crosshair by default. Switch off **Follow
crosshair** in settings to use a fixed height. The Magneto menu has
**3 m**, **5 m** and **8 m** lift heights and a **Give pistol** action.
Group mode always uses the fixed height. Opening settings drops the target.

### Troubleshooting

- **Waiting for the plugin** — Check the file layout and look for
  `MagnetoPress 0.2.15 started` in `mods/ViceHook.log`.
- **The pistol still fires** — If using Kerosene, turn off **World →
  Restricted Areas → Use Weapons**. Magneto leaves your ammunition alone.
- **Missing ped effects** — Check `ped_effects.ini` is installed and look
  for `MagnetoPress: ped native calls ready` at startup in `mods/ViceHook.log`.
  A `ped finish` line reports the particle count and result. A positive
  result means the game accepted the request. Zero means it declined.
  OverkillVI disables its finishing effect on an incompatible game build.
  No separate OverkillVI or Chainsaw install is needed.

## Build and test

Use a **Visual Studio 2022 x64 Native Tools Command Prompt** with the C++
workload, CMake 3.21 or newer and Ninja on PATH. Set `VICEHOOK_SDK`
to the ViceHook 0.27.1 SDK directory containing `inc`, `lib` and `sim`.
Run from the repository root.

```bat
set "VICEHOOK_SDK=C:\path\to\ViceHook\SDK"
Build.cmd
ctest --test-dir build-ninja --output-on-failure
cmake --install build-ninja --prefix stage
```

Copy `stage\mods` to the game folder. Leave the test simulator in
`build-ninja\vhsim`. To test the controls and
Lua events, use Python with Lupa's Lua 5.4 runtime.

```bat
python -m pip install lupa
python test_lua.py
```

The tests use simulated game calls. Verify controller input,
collision response and visual effects in story mode.

## License and credits

Magneto by Jamie is distributed under [GPL-3.0-only](LICENSE).
The bundled [OverkillVI 1.3.0](https://github.com/WinterMeat/OverkillVI/tree/2f1eb73c9ef3f297c81b40353c0fb52245494aa2)
core by WinterMeat retains its [license](vendor/OverkillVI/LICENSE)
and [credits](vendor/OverkillVI/CREDITS.md). Its VISE headers retain
their [MIT notice](vendor/OverkillVI/LICENSES/VISE-MIT.txt).

Particle names came from [Chainsaw Weapon](https://github.com/fxceless/bbc-mods/blob/main/mods/chainsaw/src/chainsaw.rs)
and [VI Explorer](https://six.mics.dev/effects). Vehicle tuning uses the
[VISE vehicle controls reference](https://github.com/letilav0/VISE/blob/main/docs/re-deep/vehicle-physics-controls-1.0.2.1.md).

Magneto uses selected [ViceHook SDK](https://github.com/0x000NULL/vicehook)
wrappers and native names derived from the ScriptHook VI GTA VI NativeDB.
See the [MIT license](VICEHOOK-MIT.txt) and [upstream notices](VICEHOOK-NOTICE.md)
for attribution and the NativeDB [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) terms.
The fixed-wing model keys were checked against the Kerosene vehicle list.
