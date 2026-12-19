# Cityscape

A city builder in the Manor Lords / SimCity tradition, written in C# for Unity. Low-poly 3D,
generated entirely from code: there is not a single imported mesh, texture, font or audio file
in this repository. Terrain, buildings, crops, vehicles, aeroplanes, people and every sound are
produced procedurally at runtime.

Grow a settlement from one dirt track and a farmhouse into a metropolis with airports, nuclear
power and ten thousand residents — while keeping it fed, watered, powered, policed and happy.

---

## Running it

1. Open the folder in **Unity 2022.3 LTS or newer** (built-in render pipeline, no extra packages).
   Unity Hub → *Add* → pick this folder. First open takes a minute while it generates meta files.
2. **Cityscape → Apply recommended project settings** from the menu bar.
3. **Cityscape → Create play scene**.
4. Press **Play**.

You land on the title screen. Press any key, pick **NEW CITY**, choose a map and begin.

That is the whole setup. There are no prefabs to place and nothing to wire up in the inspector —
`GameBootstrap` builds the world, the systems and the entire interface at runtime, and a
`[RuntimeInitializeOnLoadMethod]` spawns it even in an empty scene.

### There is no `.sln` or `.csproj` in the repository

Unity generates those itself from `Assets/`, and they hold absolute paths to your Unity install,
so they are in `.gitignore`. Open the project in **Unity first**; then `Assets → Open C# Project`
launches Visual Studio or Rider with the generated solution. Opening the folder in an IDE before
Unity has run gives you no `UnityEngine` resolution and a wall of red.

For the same reason `ProjectSettings/` holds only `ProjectVersion.txt`. Step 2 above applies the
settings the game assumes through Unity's own API — linear colour space, shadows, and keeping the
fog shader variant that the weather system needs in player builds — rather than this repository
carrying generated YAML that conflicts on every merge.

### If it will not compile

The two `.asmdef` files (`Scripts/Cityscape.asmdef` and `Editor/Cityscape.Editor.asmdef`) exist for
faster recompiles and to keep editor code out of player builds. They also tighten references: if
the first compile fails on something in `UnityEngine.UI`, **delete both `.asmdef` files** and Unity
falls back to auto-referencing everything, which always works.

> **Note:** this project has never been compiled. It was written without a Unity install to hand,
> and every file is verified only as far as a C# parser can verify it (all 62 parse clean). Expect
> to fix a handful of compile errors on first open — missing usings or an API that moved between
> Unity versions — rather than a clean first build.

---

## Controls

| | |
|---|---|
| Move camera | `W A S D` or arrow keys, or drag with the middle mouse button |
| Zoom | Mouse wheel (zooms towards the cursor), or `Page Up` / `Page Down` |
| Rotate | `,` and `.` — `[` and `]` snap in 45° steps |
| **Build wheel** | hold **`Q`**, aim, release |
| **Data views** | hold **`Tab`** |
| **Crop picker** | hold **`F`** |
| Place / drag | Left mouse. Right mouse cancels |
| Rotate building | `R` and `T` |
| Sow the field under the cursor | `Enter` |
| Speed | `Space` pauses, `1` `2` `3` |
| Quick-save / quick-load | `F5` / `F9` |
| Save and load screen | `Ctrl` `S` |
| Read the city's state aloud | `H` |
| List every control | `/` |
| Options | `Escape` |
| Resize the interface | `Ctrl` `+` / `Ctrl` `-` |

### Two ways to build, on purpose

The **radial wheel** is the Red Dead-style one: hold a key, time slows, the wheel blooms out of
the cursor, flick towards what you want and release. Categories open into nested wheels without
breaking the gesture.

The **bottom toolbar** is the SimCity one: twelve categories, every tool listed and browsable,
tooltips on everything.

They drive the same tool state. Neither is a fallback for the other — some players want the fast
gesture, some want to read every option, and some physically cannot flick-and-release.

---

## The front end

A 1980s arcade attract screen: synthwave horizon with a slitted sun and a scrolling perspective
grid, chrome pixel type, a blinking `PRESS ANY KEY TO START`, and a CRT pass with scanlines,
vignette, a slow roll bar and mains flicker.

None of it is imported. The backdrop and the CRT are two hand-written fragment shaders. The type
is a **5×7 bitmap font drawn glyph by glyph** in `PixelFont.cs` and rasterised to textures at
runtime, because Unity's built-in face is a smooth vector font and the whole character of that
era's type is visible pixels. The theme is a three-channel chiptune — pulse lead, pulse arpeggio,
noise percussion over a minor progression — synthesised like every other sound in the game.

The **new city** screen is where map size, seed, which edge the sea is on, rivers, lakes, hills,
forest and difficulty are chosen, so nothing is generated until you have decided what you want.
Loading a save from here builds a map at the save's own dimensions, which is how a save from a
large map opens even though the running game was small.

The retro styling is deliberately skin-deep. Navigation is linear and keyboard-first, every row is
announced as you move onto it, the selector blinks as a second non-colour cue, and every screen
effect is switched off by the accessibility settings — reduce-motion stops the grid, the stars and
the roll bar; no-flashing kills the flicker; high contrast drops the scanlines and vignette almost
to nothing, since both reduce the contrast of everything behind them.

## Saving

Five manual slots, three rotating autosaves (every 30 in-game days) and a quick-save, all under
`%AppData%/../LocalLow/<company>/Cityscape/Saves` — the path is shown in the save screen.

Saves are packed binary under gzip, around 150–250 kB for a full 192×192 city. A 37,000-tile map
as JSON would be several megabytes of text to parse. The format is versioned with a magic number,
so a file from a newer build is refused with a clear message instead of being read as garbage, and
buildings are stored by *name* through a string table rather than by catalogue index — so adding or
reordering buildings later does not silently corrupt old saves.

Only facts are stored. The heightmap, what you built and what you sowed cannot be recomputed, so
they go in the file. Coverage fields, pollution, land value, housing and job counts, road
connection masks and every agent are derived from those facts and rebuilt on load — which keeps the
file small and, more usefully, makes it impossible for a save to hold a pollution map that
disagrees with the factories standing on it.

Writes go to a temporary file and are moved into place, so a crash mid-save cannot destroy the
previous one.

## Accessibility

Built in from the start rather than bolted on. **Escape → Options** opens it, and it leads with
one-click presets (`Low vision`, `Colour blind`, `One-handed`, `No flashing`, `Deaf or HoH`)
because the usual failure is not missing settings but not knowing which six of thirty you need.

- **Colour vision** — four modes. Colours that *carry meaning* (zones, overlays, valid/blocked)
  are remapped onto axes the player can still separate, and pushed apart in lightness too, so
  they differ even in greyscale. Scenery keeps its natural colours.
- **Scalable interface** — `UI scale` and a separate `Text scale`, 0.8× to 2.2×. Every panel is
  built through one theme file, so the whole interface genuinely resizes.
- **High contrast** — solid fills, double-thickness borders, outlined text.
- **Screen-reader live region** — what the cursor is over, why a placement was refused, what just
  happened. `H` reads out the whole city. A `SpeechHook` is there for platform TTS.
- **Sound captions** — sirens, thunder and alarms as text, *with the direction they came from*.
- **Sticky menus** — the wheel opens on a click instead of needing a hold. One-handed play.
- **Wheel time scale** — down to a full freeze rather than slow motion.
- **Reduce motion** and **No flashing** — kills camera sway, UI bounce, flame flicker, and
  lightning.
- **Hold-to-confirm**, adjustable camera speed, stick dead zone, large cursor, strong grid snap,
  mono audio, pause-on-warning.
- Every overlay and alert is readable without colour: severity carries a glyph, utility coverage
  carries a word and a percentage, and overlays can add stripe patterns.

---

## What's in it

**World** — noise-generated terrain with a wandering coastline, inland lakes, and rivers carved
from the highlands to the sea. Soil fertility is derived from fresh water and flat ground, so the
best farmland is in the river valleys, which is what pulls you there.

**Farming** — 24 crops (wheat, barley, rye, oats, corn, onions, potatoes, carrots, turnips,
beetroot, cabbage, lettuce, tomatoes, pumpkins, strawberries, sunflowers, soybeans, flax, hops,
rice, grapes, orchards, pasture, fallow). Each has its own growing time, water demand, sowing
season, soil requirement and silhouette — you can tell onions from cabbages from across the
valley. Frost kills tender crops, drought starves everything, legumes put nitrogen back.

**Zoning** — you paint intent; the simulation grows the buildings when demand, roads, services
and land value allow. A zone with no water main stays a field until you work out why.

**~55 placeable buildings** across twelve categories, plus 15 that grow on their own, gated behind
12 progression levels.

**Utilities** — power, water and sewage all travel out from producers *along the roads*, because
the mains run under the streets. Shortfalls brown out deterministically, so you can see which
district went dark.

**Services** — police, fire, health, education, leisure and transit as radial coverage fields.
Pollution persists, drifts, and is scrubbed by trees and parks. Land value chases desirability
over a season, which is how a refinery sinks a neighbourhood and a park lifts one.

**Life** — citizens with homes, jobs and daily routines; cars, buses, lorries and tractors on
pathfound routes; fire engines that cut through the jam; aeroplanes that taxi, rotate, climb,
circle and land; boats that navigate real water.

**Weather** — season-weighted patterns from clear to storm to snow to fog. Rain waters crops and
puts out fires, drought raises fire risk, wind drives the turbines and the windmill sails, storms
cut solar output, and surfaces visibly wet and dry.

**Audio** — every sound synthesised from oscillators and filtered noise. Four ambience beds (wind,
countryside, traffic, surf) mix themselves from what is under the camera.

---

## How it's laid out

```
Assets/Cityscape/
  Scripts/
    Core/           bootstrap, clock, camera, input, placement
    World/          grid, noise, terrain generation, chunked renderer
    Meshes/         the mesh builder and every model factory
    Buildings/      catalogue, registry, roads, zoning
    Farming/        crop database and the growing simulation
    Simulation/     utilities, coverage fields, economy, population, incidents
    Agents/         pathfinder, citizens, vehicles, aircraft, boats
    Weather/        weather, sky, precipitation
    Audio/          synthesiser and mixer
    Progression/    XP, levels, milestones
    UI/             theme, radial picker, toolbar, HUD, minimap, panels
    Accessibility/  settings, colour vision, announcer, captions
  Shaders/          four hand-written shaders
  Editor/           menu items and a custom inspector
docs/design.md      why things are built the way they are
```

Roughly 20,500 lines of C#.

## Licence

MIT. See `LICENSE`.
