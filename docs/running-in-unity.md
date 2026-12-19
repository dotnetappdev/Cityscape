# Running Cityscape in Unity

The short version is in the [README](../README.md). This is everything else: what to do when
something misbehaves, where the game writes files, and the knobs worth knowing about.

---

## Which Unity version

**2022.3 LTS or newer.** The project targets the built-in render pipeline and uses no packages
beyond the ones a new Unity project already has, so it should open on anything from 2022.3 up.

Two version-sensitive spots, both of which already handle the difference:

- The built-in font was renamed from `Arial.ttf` to `LegacyRuntime.ttf` around 2022.2.
  `UiTheme.Font` tries both and falls back to an OS font if neither is there.
- `FindObjectOfType` is deprecated in Unity 6 in favour of `FindFirstObjectByType`. It still works,
  but it will warn. Changing it is a safe one-line edit per use if the warnings bother you.

If you open it on **URP or HDRP**, the custom shaders will not compile and everything will render
pink. This project is built-in pipeline; converting it would mean rewriting all six shaders.

---

## Where the game writes files

Saves go to `Application.persistentDataPath/Saves`:

| Platform | Path |
|---|---|
| Windows | `%USERPROFILE%\AppData\LocalLow\<company>\Cityscape\Saves` |
| macOS | `~/Library/Application Support/<company>/Cityscape/Saves` |
| Linux | `~/.config/unity3d/<company>/Cityscape/Saves` |

`<company>` is whatever **Apply recommended project settings** put in Player Settings. The save
screen prints the exact path at the bottom, which is quicker than working it out.

Files are `slot0..4.citysave`, `auto0..2.citysave` and `quick.citysave`. Deleting them is safe and
is the fastest way to start clean.

Accessibility and audio settings live in `PlayerPrefs`, not in those files, so they survive a
deleted save folder. Clear them with **Edit → Clear All PlayerPrefs** in the editor.

---

## Performance

It is a software-simulated city with a few hundred visible agents, so there are a few things worth
turning down on a modest machine. All of them are on the `GameBootstrap` component, or on the
scene created by **Create scene that skips the menu**:

| Setting | Effect |
|---|---|
| `Agent Density` (0.2–2) | Scales how many citizens, cars, aircraft and boats exist at once. The single biggest lever |
| Map size on the new-city screen | A 256×256 map is four times the tiles of a 128×128 one. Terrain meshing and every simulation sweep scale with it |
| `Disaster Frequency` | Zero disables fires and crime entirely |

In **Edit → Project Settings → Quality**, shadow distance is the other obvious one — the game sets
it to 220 units, which is generous. Halving it is a free win on a large city.

If the editor itself feels sluggish rather than the game, check the **Game** view is not set to a
very high resolution, and turn off the **Stats** overlay.

---

## Common runtime problems

### A pink world

Shaders did not compile or were not found. `MaterialLibrary` logs a warning and falls back to
Unity's Standard shader rather than failing outright, so the game runs but looks wrong. Check
`Assets/Cityscape/Shaders/` has all six files and read the Console for the actual shader error.

### A black screen, but the music plays

The UI canvas is drawing but the camera is not. If you pressed Play in a scene that has neither an
`AppRoot` nor a `GameBootstrap`, nothing created a camera. Use **Cityscape → Create play scene**.

### "There are no cameras rendering"

Same cause. `AppRoot` makes a camera for the menu and `CameraRig` makes the game one, so this only
appears in a scene with neither.

### No sound at all

Check the **mute audio** toggle in the Game view toolbar first — it catches everyone. After that,
the master volume lives in the options screen, and every clip is synthesised on first use, so the
very first play of a sound has a few milliseconds of hitch while it is generated.

### Fog looks right in the editor and is missing in a build

Unity strips unused fog shader variants from player builds. **Apply recommended project settings**
pins the one the sky controller uses. If you skipped that step, set *Project Settings → Graphics →
Fog Modes* to keep **Exponential Squared** by hand.

### The city looks washed out

The project expects **linear** colour space. `MeshBuilder` converts the sRGB palette to match, so
in gamma space the conversion is skipped — if you changed the colour space by hand after the game
had already built its meshes, enter and leave Play mode to rebuild them.

### Everything is frozen but the UI responds

Time is paused. Press **Space**, or check the speed buttons at the top right. The radial build
wheel also slows or freezes time while it is open, depending on the *wheel time scale* setting.

---

## Forcing a clean reimport

When Unity gets into a strange state — missing scripts, stale meta files, shaders that will not
recompile — close the editor and delete these, all of which are generated and gitignored:

```
Library/
Temp/
obj/
*.csproj
*.sln
```

Reopening takes as long as the first import did. This fixes a surprising proportion of "it worked
yesterday" problems and cannot lose any of your work, because nothing in those folders is source.

---

## How startup actually works

Worth knowing before you go looking for a prefab that does not exist.

`AppRoot` has a `[RuntimeInitializeOnLoadMethod]`, so it spawns itself after the scene loads if
nothing in the scene already provides it. It creates the camera, the canvas, the menu and the
audio, and that is all that exists until a city is asked for.

Choosing **NEW CITY** makes a `GameBootstrap`, which builds everything else in a readable sequence:
world, then systems, then camera and sky, then UI, then agents, then the wiring between them. It is
created **inactive**, has its settings assigned, and is then activated — which is the trick that
lets the menu choose a map size before `Awake` runs and generates one.

So: no prefabs, nothing to drag into an inspector field, and one file —
`Scripts/Core/GameBootstrap.cs` — that shows how the twenty-odd systems fit together.

---

## Changing the defaults

The new-city screen covers map size, seed, which edge the sea is on, rivers, lakes, hills, forest
and difficulty.

For anything beyond that, the balance numbers live in three files and nowhere else:

| File | Holds |
|---|---|
| `Scripts/Buildings/BuildingDatabase.cs` | Every building: cost, upkeep, jobs, residents, utility demand, pollution, unlock level |
| `Scripts/Farming/CropDatabase.cs` | Every crop: growth time, yield, water demand, sowing seasons, soil requirement |
| `Scripts/Progression/XpSystem.cs` | The level curve and every milestone |

The look is similarly concentrated: `Scripts/Util/Palette.cs` is effectively the art direction, and
`Scripts/UI/Retro/RetroTheme.cs` is the front end's.
