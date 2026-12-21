using System.Collections.Generic;
using UnityEngine;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Farming
{
    /// <summary>Per-tile crop state. Flat array over the map, same reasoning as <see cref="Tile"/>.</summary>
    public struct FarmTile
    {
        public CropType Crop;
        public float Growth;        // 0-1
        public float Health;        // 0-1, falls without water or in frost
        public float DaysSown;
        public bool Irrigated;
        public byte RenderedStage;  // which mesh stage is currently shown, 255 = none
        public bool ReadyToHarvest { get { return Growth >= 1f && Health > 0.15f; } }
    }

    /// <summary>
    /// Farming: sowing, growth, irrigation, frost, harvest and the food that reaches the city.
    ///
    /// Growth is driven by soil fertility, water and season. The interesting decisions come from
    /// the fact that those three things pull in different directions: the best soil is by the
    /// river where you also want your docks, thirsty crops need a pump you have to pay for, and
    /// the highest-value crops die in the first frost.
    /// </summary>
    public sealed class FarmingSystem : MonoBehaviour
    {
        private WorldGrid _grid;
        private TerrainRenderer _terrain;
        private Rng _rng;

        private FarmTile[] _farm;
        private GameObject[] _cropObjects;
        private readonly Dictionary<int, Mesh> _cropMeshCache = new Dictionary<int, Mesh>();
        private Transform _container;

        /// <summary>Water available for irrigation on a tile, supplied by the water system.</summary>
        public System.Func<Coord, bool> IrrigationCheck;

        /// <summary>Food added to the city's stores when a tile is harvested.</summary>
        public event System.Action<float, float> Harvested;   // (foodUnits, saleValue)

        /// <summary>Raised when a whole field finishes, for the notification feed.</summary>
        public event System.Action<CropType, int, float> FieldHarvested;   // (crop, tiles, food)

        public CropType DefaultCrop = CropType.Wheat;

        private readonly List<Coord> _floodBuffer = new List<Coord>(512);

        public void Initialise(WorldGrid grid, TerrainRenderer terrain, int seed)
        {
            _grid = grid;
            _terrain = terrain;
            _rng = new Rng(seed + 8821);

            int n = grid.Width * grid.Depth;
            _farm = new FarmTile[n];
            _cropObjects = new GameObject[n];
            for (int i = 0; i < n; i++)
            {
                _farm[i].Crop = CropType.Fallow;
                _farm[i].Health = 1f;
                _farm[i].RenderedStage = 255;
            }

            var go = new GameObject("Crops");
            go.transform.SetParent(transform, false);
            _container = go.transform;
        }

        public FarmTile GetFarm(Coord c)
        {
            return _grid.InBounds(c) ? _farm[_grid.Index(c.X, c.Z)] : default(FarmTile);
        }

        // ---- Sowing -------------------------------------------------------------------

        /// <summary>
        /// Sows one tile. Fails on unzoned land, on soil too poor for the crop, or out of season
        /// - and the reason is worth surfacing, so the caller gets it back.
        /// </summary>
        public bool TrySow(Coord c, CropType crop, Season season, int playerLevel, out string reason)
        {
            reason = null;
            if (!_grid.InBounds(c)) { reason = "Outside the map"; return false; }

            Tile t = _grid.Get(c);
            if (t.Zone != ZoneType.Farmland) { reason = "Not zoned as farmland"; return false; }
            if (t.BuildingId >= 0) { reason = "A building stands here"; return false; }

            CropDef def = CropDatabase.Get(crop);
            if (def.RequiredLevel > playerLevel) { reason = def.DisplayName + " is not unlocked yet"; return false; }

            float fertility = t.Fertility / 255f;
            if (fertility < def.MinFertility)
            {
                reason = "Soil is too poor for " + def.DisplayName.ToLowerInvariant();
                return false;
            }

            if (crop != CropType.Fallow && !CropDatabase.CanSow(crop, season))
            {
                reason = def.DisplayName + " cannot be sown in " + season.ToString().ToLowerInvariant();
                return false;
            }

            int i = _grid.Index(c.X, c.Z);
            _farm[i].Crop = crop;
            _farm[i].Growth = 0f;
            _farm[i].Health = 1f;
            _farm[i].DaysSown = 0f;
            RefreshCropVisual(c, true);
            return true;
        }

        /// <summary>
        /// Sows a whole connected field in one action. Dragging a crop over one tile of a field
        /// and having the rest follow is the difference between pleasant and tedious.
        /// </summary>
        public int SowField(Coord seed, CropType crop, Season season, int playerLevel, out string reason)
        {
            reason = null;
            CollectField(seed);
            int sown = 0;
            string firstFailure = null;

            for (int i = 0; i < _floodBuffer.Count; i++)
            {
                string why;
                if (TrySow(_floodBuffer[i], crop, season, playerLevel, out why)) sown++;
                else if (firstFailure == null) firstFailure = why;
            }

            if (sown == 0) reason = firstFailure ?? "Nothing to sow here";
            return sown;
        }

        /// <summary>Flood fills the contiguous farmland region containing a tile.</summary>
        private void CollectField(Coord seed)
        {
            _floodBuffer.Clear();
            if (!_grid.InBounds(seed)) return;
            if (_grid.Get(seed).Zone != ZoneType.Farmland) return;

            var open = new Queue<Coord>();
            var seen = new HashSet<int>();
            open.Enqueue(seed);
            seen.Add(_grid.Index(seed.X, seed.Z));

            while (open.Count > 0 && _floodBuffer.Count < 900)
            {
                Coord c = open.Dequeue();
                _floodBuffer.Add(c);

                for (int d = 0; d < GridMath.Neighbors4.Length; d++)
                {
                    Coord n = c + GridMath.Neighbors4[d];
                    if (!_grid.InBounds(n)) continue;
                    if (_grid.Get(n).Zone != ZoneType.Farmland) continue;
                    int idx = _grid.Index(n.X, n.Z);
                    if (!seen.Add(idx)) continue;
                    open.Enqueue(n);
                }
            }
        }

        public List<Coord> FieldAt(Coord c)
        {
            CollectField(c);
            return new List<Coord>(_floodBuffer);
        }

        // ---- Daily tick ----------------------------------------------------------------

        /// <summary>
        /// Advances every sown tile. Sampled in slices across several frames would be nicer for
        /// a huge map, but a day is a long time in game terms and one sweep of a 192x192 grid is
        /// a fraction of a millisecond.
        /// </summary>
        public void TickDay(float days, Season season, float rainfall01, bool frost)
        {
            float harvestFood = 0f;
            float harvestValue = 0f;
            int harvestTiles = 0;
            CropType harvestCrop = CropType.Fallow;

            for (int z = 0; z < _grid.Depth; z++)
            {
                for (int x = 0; x < _grid.Width; x++)
                {
                    int i = _grid.Index(x, z);
                    CropType crop = _farm[i].Crop;
                    if (crop == CropType.Fallow)
                    {
                        // Fallow ground slowly recovers fertility.
                        ref Tile rest = ref _grid.At(x, z);
                        if (rest.Zone == ZoneType.Farmland && rest.Fertility < 240)
                            rest.Fertility = (byte)Mathf.Min(255, rest.Fertility + Mathf.CeilToInt(days * 0.8f));
                        continue;
                    }

                    Tile tile = _grid.Get(x, z);
                    if (tile.Zone != ZoneType.Farmland || tile.BuildingId >= 0)
                    {
                        // The land was rezoned or built on underneath the crop.
                        ClearTile(new Coord(x, z));
                        continue;
                    }

                    CropDef def = CropDatabase.Get(crop);
                    Coord c = new Coord(x, z);

                    bool irrigated = IrrigationCheck != null && IrrigationCheck(c);
                    _farm[i].Irrigated = irrigated;

                    // Water satisfaction: rain plus irrigation against the crop's demand.
                    float supply = rainfall01 * 1.3f + (irrigated ? 1.4f : 0f) + (tile.Terrain == TerrainType.Riverbank ? 0.35f : 0f);
                    float satisfaction = Mathf.Clamp01(supply / Mathf.Max(0.2f, def.WaterDemand));

                    // Health drifts towards water satisfaction.
                    float targetHealth = Mathf.Lerp(0.15f, 1f, satisfaction);
                    _farm[i].Health = Mathf.MoveTowards(_farm[i].Health, targetHealth, days * 0.22f);

                    // Frost kills tender crops outright.
                    if (frost && def.FrostTender && _farm[i].Growth < 1f)
                    {
                        _farm[i].Health -= days * 0.6f;
                        if (_farm[i].Health <= 0f)
                        {
                            ClearTile(c);
                            continue;
                        }
                    }

                    // Growth rate: fertility and health both scale it, and winter nearly stops it.
                    float fertility = tile.Fertility / 255f;
                    float seasonFactor = SeasonGrowthFactor(season);
                    float rate = (1f / Mathf.Max(1f, def.GrowthDays))
                                 * Mathf.Lerp(0.45f, 1.25f, fertility)
                                 * Mathf.Lerp(0.3f, 1f, _farm[i].Health)
                                 * seasonFactor;

                    _farm[i].DaysSown += days;

                    if (_farm[i].Growth < 1f)
                    {
                        _farm[i].Growth = Mathf.Clamp01(_farm[i].Growth + rate * days);
                        RefreshCropVisual(c, false);
                    }
                    else
                    {
                        // Ripe: harvest it.
                        float yield = def.YieldPerTile * Mathf.Lerp(0.4f, 1.15f, fertility) * _farm[i].Health;
                        harvestFood += yield;
                        harvestValue += yield * def.UnitPrice;
                        harvestTiles++;
                        harvestCrop = crop;

                        // Cropping takes something out of the soil; legumes put it back.
                        ref Tile soil = ref _grid.At(x, z);
                        int drain = crop == CropType.Soybean ? -3 : Mathf.RoundToInt(def.YieldPerTile * 0.25f);
                        soil.Fertility = (byte)Mathf.Clamp(soil.Fertility - drain, 0, 255);

                        if (def.Perennial)
                        {
                            // Comes back without resowing, but starts part grown.
                            _farm[i].Growth = 0.35f;
                            _farm[i].DaysSown = 0f;
                        }
                        else
                        {
                            _farm[i].Crop = CropType.Fallow;
                            _farm[i].Growth = 0f;
                        }
                        RefreshCropVisual(c, true);
                    }
                }
            }

            if (harvestFood > 0f)
            {
                if (Harvested != null) Harvested(harvestFood, harvestValue);
                if (FieldHarvested != null && harvestTiles >= 4)
                    FieldHarvested(harvestCrop, harvestTiles, harvestFood);
            }
        }

        private static float SeasonGrowthFactor(Season season)
        {
            switch (season)
            {
                case Season.Spring: return 1.0f;
                case Season.Summer: return 1.2f;
                case Season.Autumn: return 0.75f;
                default: return 0.12f;
            }
        }

        // ---- Visuals -------------------------------------------------------------------

        /// <summary>
        /// Swaps a tile's crop mesh when it crosses into a new growth stage. Quantising to five
        /// stages is what makes this affordable - a field of 400 tiles shares five meshes.
        /// </summary>
        private void RefreshCropVisual(Coord c, bool force)
        {
            int i = _grid.Index(c.X, c.Z);
            CropType crop = _farm[i].Crop;

            if (crop == CropType.Fallow)
            {
                DestroyVisual(i);
                _farm[i].RenderedStage = 255;
                return;
            }

            int stage = Mathf.Clamp(
                Mathf.FloorToInt(_farm[i].Growth * (CropMeshFactory.StageCount - 1) + 0.0001f),
                0, CropMeshFactory.StageCount - 1);

            if (!force && _farm[i].RenderedStage == stage) return;
            _farm[i].RenderedStage = (byte)stage;

            GameObject go = _cropObjects[i];
            if (go == null)
            {
                go = new GameObject("Crop " + c.X + "," + c.Z);
                go.transform.SetParent(_container, false);
                go.transform.position = GridMath.TileCenter(c, _grid.Get(c).Height);
                go.AddComponent<MeshFilter>();
                var mr = go.AddComponent<MeshRenderer>();
                mr.sharedMaterial = MaterialLibrary.Opaque;
                mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
                _cropObjects[i] = go;
            }
            else
            {
                go.transform.position = GridMath.TileCenter(c, _grid.Get(c).Height);
            }

            // A per-tile rotation stops a field looking like wallpaper.
            int variant = Mathf.Abs((c.X * 73856093) ^ (c.Z * 19349663)) % 4;
            go.transform.rotation = Quaternion.Euler(0f, variant * 90f, 0f);

            go.GetComponent<MeshFilter>().sharedMesh = GetCropMesh(crop, stage, variant);
        }

        private Mesh GetCropMesh(CropType crop, int stage, int variant)
        {
            int key = ((int)crop << 8) | (stage << 4) | variant;
            Mesh mesh;
            if (_cropMeshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = CropMeshFactory.Build(crop, stage, key * 7919 + 104729);
            _cropMeshCache[key] = mesh;
            return mesh;
        }

        private void DestroyVisual(int index)
        {
            if (_cropObjects[index] == null) return;
            Destroy(_cropObjects[index]);
            _cropObjects[index] = null;
        }

        /// <summary>Called when land is rezoned, built on or bulldozed.</summary>
        public void ClearTile(Coord c)
        {
            if (!_grid.InBounds(c)) return;
            int i = _grid.Index(c.X, c.Z);
            _farm[i].Crop = CropType.Fallow;
            _farm[i].Growth = 0f;
            _farm[i].Health = 1f;
            _farm[i].RenderedStage = 255;
            DestroyVisual(i);
        }

        /// <summary>Removes every crop on the map. Used before loading a save.</summary>
        public void ClearAll()
        {
            for (int i = 0; i < _farm.Length; i++)
            {
                _farm[i].Crop = CropType.Fallow;
                _farm[i].Growth = 0f;
                _farm[i].Health = 1f;
                _farm[i].DaysSown = 0f;
                _farm[i].RenderedStage = 255;
                DestroyVisual(i);
            }
        }

        /// <summary>
        /// Restores one sown tile from a save and rebuilds its mesh. Only tiles that actually
        /// carry a crop are stored, so this is called a few hundred times rather than 37,000.
        /// </summary>
        public void RestoreTile(int tileIndex, CropType crop, float growth, float health, float daysSown)
        {
            if (tileIndex < 0 || tileIndex >= _farm.Length) return;

            _farm[tileIndex].Crop = crop;
            _farm[tileIndex].Growth = Mathf.Clamp01(growth);
            _farm[tileIndex].Health = Mathf.Clamp01(health);
            _farm[tileIndex].DaysSown = daysSown;
            _farm[tileIndex].RenderedStage = 255;

            var c = new Coord(tileIndex % _grid.Width, tileIndex / _grid.Width);
            RefreshCropVisual(c, true);
        }

        /// <summary>Every sown tile, for the save system.</summary>
        public void ForEachSownTile(System.Action<int, FarmTile> visit)
        {
            if (visit == null) return;
            for (int i = 0; i < _farm.Length; i++)
                if (_farm[i].Crop != CropType.Fallow) visit(i, _farm[i]);
        }

        // ---- Reporting -------------------------------------------------------------------

        /// <summary>Tiles under cultivation, for the statistics panel.</summary>
        public int CultivatedTiles()
        {
            int count = 0;
            for (int i = 0; i < _farm.Length; i++)
                if (_farm[i].Crop != CropType.Fallow) count++;
            return count;
        }

        /// <summary>Expected food per day across every growing tile, for the food forecast.</summary>
        public float ProjectedDailyFood()
        {
            float total = 0f;
            for (int z = 0; z < _grid.Depth; z++)
            {
                for (int x = 0; x < _grid.Width; x++)
                {
                    int i = _grid.Index(x, z);
                    if (_farm[i].Crop == CropType.Fallow) continue;

                    CropDef def = CropDatabase.Get(_farm[i].Crop);
                    float fertility = _grid.Get(x, z).Fertility / 255f;
                    total += def.YieldPerTile * Mathf.Lerp(0.4f, 1.15f, fertility) * _farm[i].Health
                             / Mathf.Max(1f, def.GrowthDays);
                }
            }
            return total;
        }

        /// <summary>Breakdown by crop, for the farming panel.</summary>
        public Dictionary<CropType, int> CropBreakdown()
        {
            var result = new Dictionary<CropType, int>();
            for (int i = 0; i < _farm.Length; i++)
            {
                CropType crop = _farm[i].Crop;
                if (crop == CropType.Fallow) continue;
                int count;
                result.TryGetValue(crop, out count);
                result[crop] = count + 1;
            }
            return result;
        }

        /// <summary>Human-readable state of a tile, used by tooltips and the announcer.</summary>
        public string DescribeTile(Coord c)
        {
            FarmTile f = GetFarm(c);
            if (f.Crop == CropType.Fallow) return "Fallow";

            CropDef def = CropDatabase.Get(f.Crop);
            string stage;
            if (f.Growth >= 1f) stage = "ready to harvest";
            else if (f.Growth > 0.7f) stage = "ripening";
            else if (f.Growth > 0.35f) stage = "growing";
            else stage = "just sown";

            string health = f.Health > 0.8f ? "healthy" : (f.Health > 0.45f ? "thirsty" : "failing");
            return string.Format("{0}, {1}, {2}{3}", def.DisplayName, stage, health,
                                 f.Irrigated ? ", irrigated" : "");
        }
    }
}
