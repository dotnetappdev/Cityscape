# Design notes

Why things are built the way they are. Useful if you are about to change something and want to
know what it was holding up.

## Everything is generated

There are no art assets. Terrain, buildings, trees, crops, cars, aeroplanes, people and every
sound are produced by code at startup.

This was partly a constraint and mostly a choice. It means:

- the repository is source only, and clones in seconds;
- the palette in `Util/Palette.cs` is effectively the art direction — change a value there and
  the whole city re-skins;
- variation is free. Every building takes a seed, so a street of forty houses is forty houses
  rather than one house forty times;
- there is nothing to keep in sync. A new crop needs a database entry and a mesh recipe, not an
  artist.

The cost is that nothing can look hand-authored, and the mesh factories are long. `MeshBuilder`
exists to keep them readable: a transform stack plus a dozen primitives, with triangles
deliberately never sharing vertices so every face is flat-shaded. That hard faceting *is* the
low-poly look; smooth normals would wash it out.

## Colour space

The project runs in **linear** colour space, because the day/night cycle and the moving sun are
most of the look and gamma lighting makes dusk muddy.

That has one consequence worth knowing about. Unity converts material and UI colours for you, but
*not* mesh vertex colours — those reach the shader exactly as written. Since every colour in the
game is an sRGB hex value in `Palette`, feeding them straight into a linear-space mesh would render
the whole city washed out. `MeshBuilder.ToRenderSpace` does the conversion once on the way into the
vertex buffer, and caches the colour-space check because it runs across hundreds of thousands of
vertices at startup.

Vertex *alpha* is deliberately left alone: it carries the emissive mask for lit windows, not a
colour.

## The grid is the contract

One tile is one world unit. Tile `(x, z)` spans `x..x+1` by `z..z+1`, so its centre is
`(x + 0.5, y, z + 0.5)`. Heights live on tile *corners*, in a `(W+1) × (D+1)` array, and a tile's
height is the average of its four.

Everything agrees on this — the terrain mesh, the road geometry, the pathfinder, the agents and
the minimap — which is the only reason they never disagree about where the ground is.

`Tile` is a struct in a flat array rather than a class. The simulation sweeps the whole grid
several times a second; chasing pointers across 37,000 heap objects would cost more than all the
rest of the simulation put together.

## Utilities follow the roads

Power, water and sewage all propagate the same way: a breadth-first spread from each producer
along road tiles, bounded by that producer's radius, spilling one tile either side of the street.

This is not how real infrastructure works, and that is the point. It gives the player one legible
rule — *no road means no services* — and it makes a substation or a water tower placed to extend
reach do something visible on the overlay. A separate pipe-laying layer would be more accurate
and much less fun.

Shortfalls brown out **deterministically**: which buildings lose service is a hash of their id
against the available ratio, so the same ones go dark each tick. Random rationing flickers, and a
flickering overlay teaches the player nothing.

## Zones are intent, not buildings

The player paints a zone; `ZoneSystem` grows buildings in it when four things line up — demand for
that zone, road access, service coverage and land value.

Growth is *sampled* rather than swept: a few hundred random tiles per day, with demand throttling
how often a tile is even considered. The cost stays flat however large the city gets, and the
visual result — buildings appearing in no particular order across a district — is what you want
anyway.

The density ladder (`BuildingDatabase.GrowablesFor`) means a well-served city centre grows upwards
on its own. The player never places an apartment tower; they make a place worth building one.

## Coverage fields are where placement gets its meaning

`CoverageFields` stamps radial contributions for every service building, diffuses pollution and
noise, and lets land value chase desirability over roughly a season.

That lag matters. A refinery does not instantly ruin a neighbourhood — it ruins it over the next
few months, by which time you have built housing nearby. A park does not instantly lift one. The
delay is what turns placement into a decision with consequences rather than a lookup.

## Agents are evidence, not simulation

`CityPopulation` knows there are 4,000 residents. `AgentManager` does not try to render 4,000
people — it keeps a budgeted sample alive, weighted towards the camera, because that is the only
place the player can count them.

The honest version of this: the numbers are the truth, the agents are the illustration. Citizens
have homes, jobs and loose daily routines because a street where everyone leaves at exactly 8am
looks mechanical, not because the economy depends on their commute.

Emergency vehicles are the exception that is deliberately *not* abstracted: a fire engine really
is dispatched from the nearest station, really does path across the city, and really does put the
fire out when it arrives. That is the one journey the player watches.

## Weather is a system input

Rainfall waters crops and dampens fires. Drought raises fire risk. Frost kills tender crops. Wind
drives the turbines, the windmill sails and the slant of the rain. Storms cut solar output.
Surfaces wet quickly and dry slowly.

If the weather only changed the sky it would be a screensaver. Wiring it into the farming and
utility maths is what makes a wet summer something you notice in the food stores.

## Accessibility is structural

The three decisions that mattered more than any individual toggle:

1. **One theme file.** Every panel, button and label is built through `UiTheme`, so `UiScale` and
   `FontScale` genuinely resize the whole interface. A UI built from prefabs would resize the
   parts someone remembered to anchor.

2. **One button class.** `UiButton` carries the tooltip, the screen-reader announcement, the focus
   ring and hold-to-confirm. Building that once is why every control has all four, instead of the
   twelve that someone got round to.

3. **Two input paths to everything.** The radial wheel and the toolbar are peers, not a feature
   and a fallback. Anything you can flick to, you can also browse, tab to, and trigger by
   shortcut.

Colour handling is worth spelling out: the game does **not** apply a colour-blindness simulation
filter over the screen. Instead, colours that carry meaning are remapped onto axes the player can
still separate, *and* pushed apart in lightness, so they remain distinct in greyscale. Scenery is
never touched, because recolouring grass helps nobody.

## Things that are deliberately missing

- **No pause between autosaves.** An autosave writes on the main thread, so a very large city
  will hitch for a frame every thirty in-game days. The fix is to capture on the main thread and
  compress and write on a background one.
- **No mod support, no localisation.** All strings are inline. A real project would pull them out.
- **No LOD or instancing.** Buildings are individual `MeshRenderer`s. Fine for a few thousand;
  a large city would want `Graphics.DrawMeshInstanced`.
- **Pathfinder uses a linear open set.** Fine at these grid sizes and honest about it; swap in a
  binary heap if profiling says so.
- **Traffic has no lanes or signals.** Vehicles offset right of the centre line and slow in
  congestion. It reads correctly and costs almost nothing.

## Saving stores facts, not conclusions

The save format holds three kinds of thing: the heightmap, what the player built, and what they
sowed. Everything else is left out and recomputed on load — coverage fields, pollution, land value,
desirability, housing and job counts, road connection masks, and every agent in the world.

That is not only about file size, though it does take a full city from megabytes to a couple of
hundred kilobytes. It is mostly about consistency. A stored pollution map can disagree with the
factories standing on it; a derived one cannot. A stored road connection mask can describe a
junction that is not there; a recomputed one cannot. Every value that *can* be derived is a value
that can go stale, and loading is exactly the moment stale values would slip through unnoticed.

Two consequences worth knowing about:

- `BuildingRegistry.Place` takes a `levelGround` switch, and loading passes `false`. Placing a
  building normally flattens the ground under it; doing that again on every load would nudge the
  terrain a little flatter each time, so a city would slowly melt over a dozen save/load cycles.
- `GameBootstrap.RecomputeDerivedState` runs the coverage fields six times rather than once,
  because land value *chases* desirability over about a season. One pass would leave a freshly
  loaded city looking uniformly mediocre until it caught up.

Buildings are stored by name through a string table, not by catalogue index. Indices are cheaper,
but they mean that inserting one building into the middle of `BuildingDatabase` silently turns
every old save's houses into power stations.

## The front end is a different problem from the HUD

The in-game interface is built from `UiTheme` and Unity's own `Text`, because it has to display
arbitrary numbers that change several times a second. The menu is built from `PixelFont`, which
rasterises strings into textures, because it displays a few dozen fixed strings and the thing that
matters is that they look like 1985.

That split is deliberate. Rasterising type allocates a texture per distinct string, which is
completely wrong for a population counter and completely right for a title. The menu caches by
string and style, and throws the cache away when the UI scale changes, since every sprite is then
the wrong size.

The backdrop is a fragment shader rather than a generated texture for the same sort of reason: the
grid has to scroll towards the viewer, and a shader gets that for free where a texture would mean
regenerating it every frame. Two things fell out of that which are worth remembering:

- The sun is measured as a distance in UV space, so it needs the screen aspect passed in or it
  renders as an ellipse on anything that is not square. The menu pushes it on every resize.
- The CRT overlay never samples what is underneath it. It draws black at a computed alpha over the
  top, which composites correctly without needing a render texture or a camera stack.

## Period styling, modern access

The temptation with a retro front end is to let the aesthetic drive the interaction - unreadable
type, colour-only selection, effects you cannot turn off. The styling here is held to the surface:

- The selector blinks as well as changing colour, so selection is never carried by hue alone.
- Navigation is linear and keyboard-first. That is both period-correct and the most accessible
  arrangement available; the mouse works, but nothing depends on it.
- Every row announces itself, including its current value on the new-city screen.
- Each screen effect has its own strength driven from the accessibility settings. Flicker and the
  roll bar go to zero on reduce-motion *or* no-flashing, because a periodically brightening screen
  is exactly what those settings exist to prevent.

The pixel font is scaled by the same UI multiplier as the rest of the game, so a player on 2x gets
a menu at 2x rather than a retro screen that ignores their settings.

## Where to start reading

`Core/GameBootstrap.cs`. It builds every system in order and then wires them together with small
delegates, so the dependency graph is written down in one readable sequence rather than implied by
what happens to be dragged into which inspector field.
