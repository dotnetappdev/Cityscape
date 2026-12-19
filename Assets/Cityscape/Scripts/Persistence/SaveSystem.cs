using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Agents;
using Cityscape.Audio;
using Cityscape.Buildings;
using Cityscape.Core;
using Cityscape.Farming;
using Cityscape.Simulation;
using Cityscape.Util;
using Cityscape.Weather;
using Cityscape.World;

namespace Cityscape.Persistence
{
    /// <summary>
    /// Captures the live city into a <see cref="SaveData"/> and puts it back again.
    ///
    /// The guiding rule is that nothing derived is stored. The heightmap, what the player built
    /// and what they sowed are facts that cannot be recomputed, so they are written. Coverage
    /// fields, pollution, land value, housing and job counts, road connection masks and every
    /// agent are *derived* from those facts, so they are thrown away and rebuilt on load. That
    /// keeps the file small and, more usefully, makes it impossible for a save to contain a
    /// pollution map that disagrees with the factories standing on it.
    /// </summary>
    public sealed class SaveSystem : MonoBehaviour
    {
        public const int ManualSlotCount = 5;
        public const int AutosaveSlotCount = 3;

        /// <summary>In-game days between autosaves. Zero disables them.</summary>
        public float AutosaveIntervalDays = 30f;

        private GameBootstrap _game;
        private AudioDirector _audio;
        private float _daysSinceAutosave;
        private int _autosaveCursor;

        /// <summary>Name shown in the slot list. The player can change it in the save panel.</summary>
        public string CityName = "New Valley";

        /// <summary>Raised after a successful save or load, so the UI can refresh.</summary>
        public event Action<string> Saved;
        public event Action<string> Loaded;

        public static string SaveDirectory
        {
            get { return Path.Combine(Application.persistentDataPath, "Saves"); }
        }

        public void Initialise(GameBootstrap game, AudioDirector audio)
        {
            _game = game;
            _audio = audio;

            if (!Directory.Exists(SaveDirectory)) Directory.CreateDirectory(SaveDirectory);

            // Continue the autosave rotation rather than always overwriting the first slot.
            _autosaveCursor = NewestAutosaveIndex() + 1;
        }

        // ---- Paths -------------------------------------------------------------

        public static string SlotPath(int slot)
        {
            return Path.Combine(SaveDirectory, "slot" + slot + ".citysave");
        }

        public static string AutosavePath(int index)
        {
            return Path.Combine(SaveDirectory, "auto" + index + ".citysave");
        }

        public static string QuickSavePath
        {
            get { return Path.Combine(SaveDirectory, "quick.citysave"); }
        }

        // ---- Autosave ------------------------------------------------------------

        private void Update()
        {
            if (_game == null || AutosaveIntervalDays <= 0f) return;

            _daysSinceAutosave += _game.Clock.DeltaDays;
            if (_daysSinceAutosave < AutosaveIntervalDays) return;

            _daysSinceAutosave = 0f;
            Autosave();
        }

        public void Autosave()
        {
            int index = Mathf.Abs(_autosaveCursor) % AutosaveSlotCount;
            _autosaveCursor = index + 1;

            if (WriteTo(AutosavePath(index), "Autosave"))
                Announcer.Say("Autosaved", AnnouncePriority.Polite);
        }

        private int NewestAutosaveIndex()
        {
            long newest = 0;
            int best = -1;

            for (int i = 0; i < AutosaveSlotCount; i++)
            {
                SaveHeader header = SaveFormat.ReadHeader(AutosavePath(i));
                if (header == null) continue;
                if (header.SavedAtUtcTicks > newest)
                {
                    newest = header.SavedAtUtcTicks;
                    best = i;
                }
            }
            return best;
        }

        // ---- Public operations -------------------------------------------------------

        public bool SaveToSlot(int slot)
        {
            return WriteTo(SlotPath(slot), CityName);
        }

        public bool QuickSave()
        {
            return WriteTo(QuickSavePath, CityName);
        }

        public bool LoadFromSlot(int slot)
        {
            return LoadFrom(SlotPath(slot));
        }

        public bool QuickLoad()
        {
            return LoadFrom(QuickSavePath);
        }

        /// <summary>
        /// Loads any save file. Public so the save panel can load an autosave through exactly the
        /// same validation as a manual slot - an earlier version let the panel call Apply directly,
        /// which skipped the map-size check and would have thrown on a mismatched map.
        /// </summary>
        public bool LoadFromPath(string path)
        {
            return LoadFrom(path);
        }

        public bool DeleteSlot(int slot)
        {
            return Delete(SlotPath(slot));
        }

        public static bool Delete(string path)
        {
            try
            {
                if (!File.Exists(path)) return false;
                File.Delete(path);
                return true;
            }
            catch (Exception e)
            {
                Debug.LogError("[Cityscape] Could not delete " + path + ": " + e.Message);
                return false;
            }
        }

        /// <summary>Headers for every manual slot, with nulls for empty ones.</summary>
        public SaveHeader[] ListManualSlots()
        {
            var headers = new SaveHeader[ManualSlotCount];
            for (int i = 0; i < ManualSlotCount; i++) headers[i] = SaveFormat.ReadHeader(SlotPath(i));
            return headers;
        }

        public SaveHeader[] ListAutosaves()
        {
            var headers = new SaveHeader[AutosaveSlotCount];
            for (int i = 0; i < AutosaveSlotCount; i++) headers[i] = SaveFormat.ReadHeader(AutosavePath(i));
            return headers;
        }

        private bool WriteTo(string path, string nameForHeader)
        {
            if (_game == null) return false;

            try
            {
                SaveData data = Capture(nameForHeader);
                SaveFormat.Write(path, data);

                if (_audio != null) _audio.PlayUi(SoundId.UiConfirm);
                if (Saved != null) Saved(path);

                Debug.Log("[Cityscape] Saved to " + path);
                return true;
            }
            catch (Exception e)
            {
                Debug.LogError("[Cityscape] Save failed: " + e);
                if (_audio != null) _audio.PlayUi(SoundId.UiError);
                Announcer.Say("Save failed. See the console for details.", AnnouncePriority.Assertive);
                return false;
            }
        }

        private bool LoadFrom(string path)
        {
            if (_game == null) return false;

            if (!File.Exists(path))
            {
                if (_audio != null) _audio.PlayUi(SoundId.UiError);
                Announcer.Say("There is nothing saved there", AnnouncePriority.Assertive);
                return false;
            }

            SaveData data = SaveFormat.Read(path);
            if (data == null)
            {
                if (_audio != null) _audio.PlayUi(SoundId.UiError);
                Announcer.Say("That save could not be read", AnnouncePriority.Assertive);
                return false;
            }

            // A save from a differently sized map cannot be poured into this grid.
            if (data.Header.MapWidth != _game.Grid.Width || data.Header.MapDepth != _game.Grid.Depth)
            {
                Announcer.Say(string.Format(
                    "That save is a {0} by {1} map and this one is {2} by {3}. Restart with matching dimensions to load it.",
                    data.Header.MapWidth, data.Header.MapDepth, _game.Grid.Width, _game.Grid.Depth),
                    AnnouncePriority.Assertive);
                if (_audio != null) _audio.PlayUi(SoundId.UiError);
                return false;
            }

            try
            {
                Apply(data);
                if (_audio != null) _audio.PlayUi(SoundId.UiConfirm);
                if (Loaded != null) Loaded(path);

                Announcer.Say("Loaded " + data.Header.CityName + ", " + data.Header.Describe(),
                    AnnouncePriority.Assertive);
                return true;
            }
            catch (Exception e)
            {
                Debug.LogError("[Cityscape] Load failed partway through: " + e);
                Announcer.Say("Loading failed. The city may be in a broken state - reload or restart.",
                    AnnouncePriority.Assertive);
                return false;
            }
        }

        // ---- Capture -------------------------------------------------------------------

        public SaveData Capture(string nameForHeader)
        {
            WorldGrid grid = _game.Grid;
            int tileCount = grid.Width * grid.Depth;

            var data = new SaveData();
            data.Terrain = _game.Terrain;

            // ---- Grid ------------------------------------------------------
            data.Corners = (float[])grid.RawCorners.Clone();
            data.WaterLevels = (float[])grid.RawWaterLevels.Clone();

            data.TerrainTypes = new byte[tileCount];
            data.Zones = new byte[tileCount];
            data.Flags = new ushort[tileCount];
            data.Fertility = new byte[tileCount];
            data.TreeDensity = new byte[tileCount];

            Tile[] tiles = grid.RawTiles;
            for (int i = 0; i < tileCount; i++)
            {
                data.TerrainTypes[i] = (byte)tiles[i].Terrain;
                data.Zones[i] = (byte)tiles[i].Zone;
                data.Flags[i] = (ushort)tiles[i].Flags;
                data.Fertility[i] = tiles[i].Fertility;
                data.TreeDensity[i] = tiles[i].TreeDensity;
            }

            // ---- Roads -------------------------------------------------------
            RoadClass[] classes = _game.Roads.RawClasses;
            data.RoadClasses = new byte[classes.Length];
            for (int i = 0; i < classes.Length; i++) data.RoadClasses[i] = (byte)classes[i];
            data.RoadWear = _game.Roads.WearAsBytes();

            // ---- Buildings -----------------------------------------------------
            IReadOnlyList<BuildingInstance> buildings = _game.Buildings.Buildings;
            for (int i = 0; i < buildings.Count; i++)
            {
                BuildingInstance b = buildings[i];
                if (b == null) continue;

                data.Buildings.Add(new BuildingRecord
                {
                    DefIndex = data.Intern(b.Def.Id),
                    OriginX = b.Origin.X,
                    OriginZ = b.Origin.Z,
                    Rotation = (byte)(b.Rotation & 3),
                    Seed = b.Seed,
                    BuildProgress = b.BuildProgress,
                    StaffedJobs = b.StaffedJobs,
                    Occupants = b.Occupants,
                    Condition = b.Condition,
                    FoodStored = b.FoodStored,
                    AgeDays = b.AgeDays,
                    OnFire = b.OnFire,
                    FireIntensity = b.FireIntensity
                });
            }

            // ---- Crops ----------------------------------------------------------
            _game.Farming.ForEachSownTile((index, farm) =>
            {
                data.Farms.Add(new FarmRecord
                {
                    TileIndex = index,
                    Crop = (byte)farm.Crop,
                    Growth = farm.Growth,
                    Health = farm.Health,
                    DaysSown = farm.DaysSown
                });
            });

            // ---- Everything else ----------------------------------------------------
            CityEconomy economy = _game.Economy;
            data.Funds = economy.Funds;
            data.ResidentialTax = economy.ResidentialTax;
            data.CommercialTax = economy.CommercialTax;
            data.IndustrialTax = economy.IndustrialTax;
            data.AgriculturalTax = economy.AgriculturalTax;
            data.LoanPrincipal = economy.LoanPrincipal;

            CityPopulation population = _game.Population;
            data.Population = population.Population;
            data.Happiness = population.Happiness;
            data.EducationLevel = population.EducationLevel;
            data.FoodStores = population.FoodStores;

            data.TotalDays = _game.Clock.TotalDays;
            data.SpeedIndex = _game.Clock.SpeedIndex;

            WeatherSystem weather = _game.WeatherSystem;
            data.WeatherCurrent = (int)weather.Current;
            data.WeatherNext = (int)weather.Next;
            data.WeatherTransition = weather.Transition;
            data.Wind = weather.Wind;
            data.WindDirection = weather.WindDirection;
            data.Dryness = weather.Dryness;
            data.Wetness = weather.Wetness;

            data.Level = _game.Xp.Level;
            data.Xp = _game.Xp.Xp;
            data.AchievedMilestones = _game.Xp.SerialiseAchieved();

            float camX, camZ, camYaw, camDistance;
            _game.CameraRig.CaptureView(out camX, out camZ, out camYaw, out camDistance);
            data.CameraX = camX;
            data.CameraZ = camZ;
            data.CameraYaw = camYaw;
            data.CameraDistance = camDistance;

            // ---- Header ------------------------------------------------------------------
            data.Header.CityName = string.IsNullOrEmpty(nameForHeader) ? CityName : nameForHeader;
            data.Header.SavedAtUtcTicks = DateTime.UtcNow.Ticks;
            data.Header.GameVersion = Application.version;
            data.Header.DayNumber = _game.Clock.DayNumber;
            data.Header.Year = _game.Clock.Year;
            data.Header.Season = (int)_game.Clock.Season;
            data.Header.Population = population.Population;
            data.Header.Funds = economy.Funds;
            data.Header.Level = _game.Xp.Level;
            data.Header.LevelTitle = _game.Xp.LevelTitle();
            data.Header.MapWidth = grid.Width;
            data.Header.MapDepth = grid.Depth;
            data.Header.Seed = data.Terrain.Seed;

            return data;
        }

        // ---- Restore ---------------------------------------------------------------------

        /// <summary>
        /// Pours a save back into the running game. Order matters here: the grid has to be in
        /// place before roads, roads before buildings (they need frontage), and everything before
        /// the derived fields are recomputed.
        /// </summary>
        public void Apply(SaveData data)
        {
            WorldGrid grid = _game.Grid;
            int tileCount = grid.Width * grid.Depth;

            // ---- 1. Tear down what is standing ---------------------------------
            _game.Agents.ClearAll();
            _game.Incidents.ClearAll();
            _game.Farming.ClearAll();
            _game.Buildings.ClearAll();
            _game.Roads.ClearAll();

            // ---- 2. The ground ---------------------------------------------------
            if (data.Corners != null && data.Corners.Length == grid.RawCorners.Length)
                Array.Copy(data.Corners, grid.RawCorners, data.Corners.Length);

            if (data.WaterLevels != null && data.WaterLevels.Length == grid.RawWaterLevels.Length)
                Array.Copy(data.WaterLevels, grid.RawWaterLevels, data.WaterLevels.Length);

            Tile[] tiles = grid.RawTiles;
            for (int i = 0; i < tileCount; i++)
            {
                if (data.TerrainTypes != null && i < data.TerrainTypes.Length)
                    tiles[i].Terrain = (TerrainType)data.TerrainTypes[i];

                if (data.Zones != null && i < data.Zones.Length)
                    tiles[i].Zone = (ZoneType)data.Zones[i];

                if (data.Fertility != null && i < data.Fertility.Length)
                    tiles[i].Fertility = data.Fertility[i];

                if (data.TreeDensity != null && i < data.TreeDensity.Length)
                    tiles[i].TreeDensity = data.TreeDensity[i];

                if (data.Flags != null && i < data.Flags.Length)
                {
                    // Road, bridge and occupied are re-asserted by the road and building restores
                    // below, so they are masked out here rather than trusted from the file.
                    var saved = (TileFlags)data.Flags[i];
                    saved &= ~(TileFlags.Road | TileFlags.Bridge | TileFlags.Occupied);
                    tiles[i].Flags = saved;
                }

                tiles[i].BuildingId = -1;
                tiles[i].RoadId = -1;
            }

            grid.RebuildTileHeights();

            // ---- 3. Roads ---------------------------------------------------------
            _game.Roads.RestoreFrom(data.RoadClasses, data.RoadWear);

            // ---- 4. Buildings -------------------------------------------------------
            var refires = new List<BuildingInstance>();

            for (int i = 0; i < data.Buildings.Count; i++)
            {
                BuildingRecord record = data.Buildings[i];
                BuildingDef def = BuildingDatabase.Get(data.Resolve(record.DefIndex));

                if (def == null)
                {
                    // A building from a newer version of the catalogue, or a renamed id. Skip it
                    // rather than aborting the whole load.
                    Debug.LogWarning("[Cityscape] Save references unknown building '"
                                     + data.Resolve(record.DefIndex) + "'; skipping it.");
                    continue;
                }

                BuildingInstance instance = _game.Buildings.Place(
                    def,
                    new Coord(record.OriginX, record.OriginZ),
                    record.Rotation,
                    record.Seed,
                    record.BuildProgress >= 1f,
                    false);                       // do not re-level the ground

                instance.BuildProgress = record.BuildProgress;
                instance.StaffedJobs = record.StaffedJobs;
                instance.Occupants = record.Occupants;
                instance.Condition = record.Condition;
                instance.FoodStored = record.FoodStored;
                instance.AgeDays = record.AgeDays;
                _game.Buildings.ApplyConstructionVisual(instance);

                if (record.OnFire) refires.Add(instance);
            }

            // ---- 5. Crops ------------------------------------------------------------
            for (int i = 0; i < data.Farms.Count; i++)
            {
                FarmRecord f = data.Farms[i];
                _game.Farming.RestoreTile(f.TileIndex, (CropType)f.Crop, f.Growth, f.Health, f.DaysSown);
            }

            // ---- 6. Bookkeeping ----------------------------------------------------------
            _game.Zones.RecountZones();

            _game.Economy.RestoreFrom(data.Funds, data.ResidentialTax, data.CommercialTax,
                                      data.IndustrialTax, data.AgriculturalTax, data.LoanPrincipal);

            _game.Population.RestoreFrom(data.Population, data.Happiness, data.EducationLevel, data.FoodStores);

            _game.Clock.SetTime(data.TotalDays);
            _game.Clock.SpeedIndex = data.SpeedIndex;

            _game.WeatherSystem.RestoreFrom(
                (WeatherKind)data.WeatherCurrent, (WeatherKind)data.WeatherNext, data.WeatherTransition,
                data.Wind, data.WindDirection, data.Dryness, data.Wetness);

            _game.Xp.RestoreFrom(data.Level, data.Xp, data.AchievedMilestones);

            _game.CameraRig.RestoreView(data.CameraX, data.CameraZ, data.CameraYaw, data.CameraDistance);

            CityName = data.Header.CityName;

            // ---- 7. Rebuild everything derived ------------------------------------------------
            _game.TerrainView.MarkAllDirty();
            _game.RecomputeDerivedState();

            // Relight fires only after the simulation knows about the buildings, so the fire
            // service can start responding on the very first tick.
            for (int i = 0; i < refires.Count; i++) _game.Incidents.StartFire(refires[i]);

            _daysSinceAutosave = 0f;
        }
    }
}
