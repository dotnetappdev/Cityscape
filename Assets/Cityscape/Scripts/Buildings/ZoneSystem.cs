using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Buildings
{
    /// <summary>
    /// Zoning: the player paints intent, the simulation grows buildings.
    ///
    /// Growth is deliberately gated on four things - demand for that zone, road access, service
    /// coverage and land value. A zone with no water main or no school stays a field, and the
    /// player has to work out which of the four is missing. That tension is the game.
    /// </summary>
    public sealed class ZoneSystem : MonoBehaviour
    {
        private WorldGrid _grid;
        private RoadNetwork _roads;
        private BuildingRegistry _buildings;
        private TerrainRenderer _terrain;
        private Rng _rng;

        private readonly List<Coord> _candidates = new List<Coord>(256);

        /// <summary>Set by the demand system each tick, 0-1 per zone type.</summary>
        public System.Func<ZoneType, float> DemandProvider;

        /// <summary>Set by the land-value system, 0-1 per tile.</summary>
        public System.Func<Coord, float> LandValueProvider;

        /// <summary>Returns true when a tile has enough of the services a home or shop needs.</summary>
        public System.Func<Coord, ZoneType, bool> ServiceCheck;

        /// <summary>Raised when a building grows, so the economy can charge nothing and XP can fire.</summary>
        public event System.Action<BuildingInstance> BuildingGrown;

        /// <summary>How many tiles are painted with each zone type.</summary>
        private readonly Dictionary<ZoneType, int> _zoneTileCounts = new Dictionary<ZoneType, int>();

        public void Initialise(WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings, TerrainRenderer terrain, int seed)
        {
            _grid = grid;
            _roads = roads;
            _buildings = buildings;
            _terrain = terrain;
            _rng = new Rng(seed + 5501);
        }

        public int TilesZoned(ZoneType zone)
        {
            int count;
            return _zoneTileCounts.TryGetValue(zone, out count) ? count : 0;
        }

        // ---- Painting ---------------------------------------------------------------------

        /// <summary>Paints one tile. Returns true if it changed, so the caller can bill for it.</summary>
        public bool Paint(Coord c, ZoneType zone)
        {
            if (!_grid.InBounds(c)) return false;

            ref Tile t = ref _grid.At(c.X, c.Z);
            if (t.IsWater) return false;
            if ((t.Flags & TileFlags.Blocked) != 0) return false;
            if (_roads.HasRoad(c)) return false;
            if (t.BuildingId >= 0) return false;
            if (t.Zone == zone) return false;

            // Farmland wants decent soil; everything else does not care.
            if (zone == ZoneType.Farmland && t.Fertility < 40) return false;

            if (t.Zone != ZoneType.None) Decrement(t.Zone);
            t.Zone = zone;
            if (zone != ZoneType.None) Increment(zone);

            _terrain.MarkTileDirty(c);
            return true;
        }

        public bool Clear(Coord c)
        {
            return Paint(c, ZoneType.None);
        }

        private void Increment(ZoneType zone)
        {
            int count;
            _zoneTileCounts.TryGetValue(zone, out count);
            _zoneTileCounts[zone] = count + 1;
        }

        private void Decrement(ZoneType zone)
        {
            int count;
            if (_zoneTileCounts.TryGetValue(zone, out count))
                _zoneTileCounts[zone] = Mathf.Max(0, count - 1);
        }

        /// <summary>
        /// Recounts the painted tiles from the grid. Zones live in <see cref="Tile.Zone"/>, so a
        /// loaded save restores them with the grid itself - but the running totals this class
        /// keeps for the statistics panel have to be rebuilt.
        /// </summary>
        public void RecountZones()
        {
            _zoneTileCounts.Clear();

            for (int z = 0; z < _grid.Depth; z++)
            {
                for (int x = 0; x < _grid.Width; x++)
                {
                    ZoneType zone = _grid.Get(x, z).Zone;
                    if (zone != ZoneType.None) Increment(zone);
                }
            }
        }

        // ---- Growth -------------------------------------------------------------------------

        /// <summary>
        /// Called once per simulation day. Walks a sample of zoned tiles and tries to start one
        /// or two buildings where the conditions are right. Sampling rather than sweeping the
        /// whole map keeps the cost flat however big the city gets.
        /// </summary>
        public void TickGrowth(int playerLevel, int maxStarts = 3)
        {
            if (DemandProvider == null) return;

            int started = 0;
            int attempts = 0;
            int maxAttempts = 240;

            while (started < maxStarts && attempts < maxAttempts)
            {
                attempts++;

                int x = _rng.Range(0, _grid.Width);
                int z = _rng.Range(0, _grid.Depth);
                Coord c = new Coord(x, z);

                Tile t = _grid.Get(c);
                if (t.Zone == ZoneType.None || t.Zone == ZoneType.Farmland || t.Zone == ZoneType.Park) continue;
                if (t.BuildingId >= 0) continue;
                if (t.IsWater || (t.Flags & TileFlags.Blocked) != 0) continue;

                float demand = DemandProvider(t.Zone);
                if (demand <= 0.08f) continue;

                // Demand throttles how often a tile even gets considered.
                if (!_rng.Chance(Mathf.Clamp01(demand))) continue;

                if (TryGrowAt(c, t.Zone, playerLevel)) started++;
            }
        }

        private bool TryGrowAt(Coord origin, ZoneType zone, int playerLevel)
        {
            if (ServiceCheck != null && !ServiceCheck(origin, zone)) return false;

            float landValue = LandValueProvider != null ? LandValueProvider(origin) : 0.3f;

            // Pick the densest tier the land will currently support.
            List<BuildingDef> ladder = BuildingDatabase.GrowablesFor(zone);
            BuildingDef chosen = null;
            for (int i = ladder.Count - 1; i >= 0; i--)
            {
                if (ladder[i].MinLandValue <= landValue)
                {
                    chosen = ladder[i];
                    break;
                }
            }
            if (chosen == null) return false;

            // Try the four rotations, and nudge the origin so a 3x2 building can still fit when
            // the sampled tile happens to be its far corner.
            for (int attempt = 0; attempt < 6; attempt++)
            {
                int rotation = _rng.Range(0, 4);
                int sx = (rotation % 2 == 0) ? chosen.SizeX : chosen.SizeZ;
                int sz = (rotation % 2 == 0) ? chosen.SizeZ : chosen.SizeX;

                Coord tryOrigin = new Coord(
                    origin.X - _rng.Range(0, sx),
                    origin.Z - _rng.Range(0, sz));

                if (!FootprintIsZoned(tryOrigin, sx, sz, zone)) continue;

                var result = _buildings.Validate(chosen, tryOrigin, rotation, playerLevel, int.MaxValue);
                if (result != BuildingRegistry.PlacementResult.Ok) continue;

                BuildingInstance instance = _buildings.Place(chosen, tryOrigin, rotation, _rng.Range(0, 100000));
                if (BuildingGrown != null) BuildingGrown(instance);
                return true;
            }

            return false;
        }

        /// <summary>Every tile under the footprint must carry the same zone.</summary>
        private bool FootprintIsZoned(Coord origin, int sizeX, int sizeZ, ZoneType zone)
        {
            if (!_grid.InBounds(origin, sizeX, sizeZ)) return false;

            foreach (Coord c in GridMath.Footprint(origin, sizeX, sizeZ))
            {
                Tile t = _grid.Get(c);
                if (t.Zone != zone) return false;
                if (t.BuildingId >= 0) return false;
                if (t.IsWater || (t.Flags & TileFlags.Blocked) != 0) return false;
                if (_roads.HasRoad(c)) return false;
            }
            return true;
        }

        /// <summary>
        /// Abandonment. A building with no services for long enough empties out and is removed,
        /// freeing the zone to try again - which is how a badly served district visibly decays.
        /// </summary>
        public void TickDecay(float days, System.Action<BuildingInstance> onAbandoned)
        {
            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete || !b.Def.IsGrowable) continue;

                bool starved = !b.HasPower || !b.HasWater || !b.HasRoadAccess;
                if (starved) b.Condition -= days * 0.09f;
                else b.Condition = Mathf.Min(1f, b.Condition + days * 0.04f);

                if (b.Condition <= 0f)
                {
                    if (onAbandoned != null) onAbandoned(b);
                    _buildings.Demolish(b, 0f);
                }
            }
        }

        /// <summary>Zone colour for the overlay, routed through the accessibility palette.</summary>
        public static Color ZoneColor(ZoneType zone, ColorVisionMode mode)
        {
            Color c;
            switch (zone)
            {
                case ZoneType.ResidentialLow: c = Palette.Hex("5BC27A"); break;
                case ZoneType.ResidentialMedium: c = Palette.Hex("3FA862"); break;
                case ZoneType.ResidentialHigh: c = Palette.Hex("24754A"); break;
                case ZoneType.CommercialLow: c = Palette.Hex("4FA8D4"); break;
                case ZoneType.CommercialHigh: c = Palette.Hex("2F6FB5"); break;
                case ZoneType.Office: c = Palette.Hex("7A8CD4"); break;
                case ZoneType.Industrial: c = Palette.Hex("D4A03A"); break;
                case ZoneType.Farmland: c = Palette.Hex("C2B45A"); break;
                case ZoneType.Park: c = Palette.Hex("8FD46A"); break;
                default: return new Color(0f, 0f, 0f, 0f);
            }

            c = Accessibility.ColorVision.Adapt(c, mode);
            c.a = 0.62f;
            return c;
        }
    }
}
