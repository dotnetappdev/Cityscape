using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Simulation
{
    /// <summary>
    /// Power, water and sewage.
    ///
    /// All three travel the same way: out from a producer along the road network, because the
    /// mains run under the streets. That single rule gives the player something legible to plan
    /// around - no road means no services - and it means a substation or a water tower placed to
    /// extend reach does something visible on the overlay.
    ///
    /// Supply and demand are balanced globally afterwards. If demand exceeds supply the network
    /// browns out: a share of connected buildings lose service, chosen stably by id so the same
    /// buildings go dark each tick rather than flickering at random.
    /// </summary>
    public sealed class UtilityNetworks
    {
        private readonly WorldGrid _grid;
        private readonly RoadNetwork _roads;
        private readonly BuildingRegistry _buildings;

        private readonly bool[] _poweredTiles;
        private readonly bool[] _wateredTiles;
        private readonly bool[] _seweredTiles;

        private readonly int[] _visitStamp;
        private int _stamp;
        private readonly Queue<int> _frontier = new Queue<int>(1024);
        private readonly int[] _distance;

        // ---- Totals, published for the HUD -------------------------------------------
        public float PowerSupply { get; private set; }
        public float PowerDemand { get; private set; }
        public float WaterSupply { get; private set; }
        public float WaterDemand { get; private set; }
        public float SewageCapacity { get; private set; }
        public float SewageOutput { get; private set; }

        public float PowerBalance { get { return PowerDemand <= 0.01f ? 1f : Mathf.Clamp01(PowerSupply / PowerDemand); } }
        public float WaterBalance { get { return WaterDemand <= 0.01f ? 1f : Mathf.Clamp01(WaterSupply / WaterDemand); } }
        public float SewageBalance { get { return SewageOutput <= 0.01f ? 1f : Mathf.Clamp01(SewageCapacity / SewageOutput); } }

        public UtilityNetworks(WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings)
        {
            _grid = grid;
            _roads = roads;
            _buildings = buildings;

            int n = grid.Width * grid.Depth;
            _poweredTiles = new bool[n];
            _wateredTiles = new bool[n];
            _seweredTiles = new bool[n];
            _visitStamp = new int[n];
            _distance = new int[n];
        }

        public bool IsPowered(Coord c) { return _grid.InBounds(c) && _poweredTiles[_grid.Index(c.X, c.Z)]; }
        public bool IsWatered(Coord c) { return _grid.InBounds(c) && _wateredTiles[_grid.Index(c.X, c.Z)]; }
        public bool IsSewered(Coord c) { return _grid.InBounds(c) && _seweredTiles[_grid.Index(c.X, c.Z)]; }

        /// <summary>
        /// Rebuilds all three networks. Called a few times a second rather than every frame -
        /// utilities do not change between one frame and the next.
        /// </summary>
        public void Recalculate(float brownoutRatio = 1f)
        {
            System.Array.Clear(_poweredTiles, 0, _poweredTiles.Length);
            System.Array.Clear(_wateredTiles, 0, _wateredTiles.Length);
            System.Array.Clear(_seweredTiles, 0, _seweredTiles.Length);

            PowerSupply = 0f; PowerDemand = 0f;
            WaterSupply = 0f; WaterDemand = 0f;
            SewageCapacity = 0f; SewageOutput = 0f;

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;

            // Pass one: totals, and spread each producer's reach along the roads.
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete) continue;
                BuildingDef def = b.Def;

                PowerSupply += def.PowerProduced;
                WaterSupply += def.WaterProduced;
                SewageCapacity += def.SewageCapacity;
                PowerDemand += def.PowerDemand;
                WaterDemand += def.WaterDemand;
                SewageOutput += def.SewageOutput;

                if (def.UtilityRadius <= 0f) continue;

                if (def.PowerProduced > 0.01f || def.Id == "power_substation")
                    Spread(b, def.UtilityRadius, _poweredTiles);

                if (def.WaterProduced > 0.01f || def.Id == "water_tower")
                    Spread(b, def.UtilityRadius, _wateredTiles);

                if (def.SewageCapacity > 0.01f)
                    Spread(b, def.UtilityRadius, _seweredTiles);
            }

            // Pass two: hand the result to each building and apply brownouts.
            float powerRatio = Mathf.Clamp01(brownoutRatio * PowerBalance);
            float waterRatio = Mathf.Clamp01(brownoutRatio * WaterBalance);
            float sewageRatio = Mathf.Clamp01(SewageBalance);

            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null) continue;

                bool poweredByNetwork = FootprintTouches(b, _poweredTiles);
                bool wateredByNetwork = FootprintTouches(b, _wateredTiles);
                bool seweredByNetwork = FootprintTouches(b, _seweredTiles);

                // Producers always serve themselves.
                if (b.Def.PowerProduced > 0.01f) poweredByNetwork = true;
                if (b.Def.WaterProduced > 0.01f) wateredByNetwork = true;
                if (b.Def.SewageCapacity > 0.01f) seweredByNetwork = true;

                // Deterministic rationing: the lowest ids keep service during a shortfall, so a
                // brownout is stable and the player can see which districts went dark.
                bool rationedPower = Ration(b.Id, powerRatio);
                bool rationedWater = Ration(b.Id, waterRatio);
                bool rationedSewage = Ration(b.Id, sewageRatio);

                b.HasPower = poweredByNetwork && (b.Def.PowerDemand <= 0.01f || rationedPower);
                b.HasWater = wateredByNetwork && (b.Def.WaterDemand <= 0.01f || rationedWater);
                b.HasSewage = seweredByNetwork && (b.Def.SewageOutput <= 0.01f || rationedSewage);

                Coord door;
                b.HasRoadAccess = !b.Def.RequiresRoad ||
                    _grid.TryFindAdjacentRoad(b.Origin, b.SizeX, b.SizeZ, out door);
            }
        }

        /// <summary>Stable pseudo-random rationing keyed on the building id.</summary>
        private static bool Ration(int id, float ratio)
        {
            if (ratio >= 0.999f) return true;
            if (ratio <= 0.001f) return false;
            // Hash the id into 0-1 and keep it if it falls under the available ratio.
            uint h = (uint)id * 2654435761u;
            h ^= h >> 15;
            float v = (h & 0xFFFFu) / 65535f;
            return v < ratio;
        }

        /// <summary>
        /// Breadth-first spread from a producer out along road tiles, limited by radius. Tiles
        /// immediately around the producer are served even without a road, so a farm well works
        /// for the fields beside it.
        /// </summary>
        private void Spread(BuildingInstance producer, float radius, bool[] field)
        {
            _stamp++;
            _frontier.Clear();

            int maxDistance = Mathf.CeilToInt(radius);

            // Seed: the footprint and anything directly adjacent to it.
            foreach (Coord c in GridMath.Footprint(producer.Origin, producer.SizeX, producer.SizeZ))
            {
                foreach (Coord n in GridMath.Disc(c, 2.2f))
                {
                    if (!_grid.InBounds(n)) continue;
                    int idx = _grid.Index(n.X, n.Z);
                    field[idx] = true;

                    if (_visitStamp[idx] == _stamp) continue;
                    if (!_roads.HasRoad(n)) continue;

                    _visitStamp[idx] = _stamp;
                    _distance[idx] = 0;
                    _frontier.Enqueue(idx);
                }
            }

            // Walk the road network.
            while (_frontier.Count > 0)
            {
                int idx = _frontier.Dequeue();
                int d = _distance[idx];
                if (d >= maxDistance) continue;

                int x = idx % _grid.Width;
                int z = idx / _grid.Width;

                for (int dir = 0; dir < 4; dir++)
                {
                    Coord n = new Coord(x + GridMath.Neighbors4[dir].X, z + GridMath.Neighbors4[dir].Z);
                    if (!_grid.InBounds(n)) continue;
                    if (!_roads.HasRoad(n)) continue;

                    int ni = _grid.Index(n.X, n.Z);
                    if (_visitStamp[ni] == _stamp) continue;

                    _visitStamp[ni] = _stamp;
                    _distance[ni] = d + 1;
                    field[ni] = true;
                    _frontier.Enqueue(ni);

                    // Service spills one tile either side of the street, which is where the
                    // buildings fronting it actually are.
                    for (int side = 0; side < 4; side++)
                    {
                        Coord s = n + GridMath.Neighbors4[side];
                        if (_grid.InBounds(s)) field[_grid.Index(s.X, s.Z)] = true;
                    }
                }
            }
        }

        private bool FootprintTouches(BuildingInstance b, bool[] field)
        {
            foreach (Coord c in GridMath.Footprint(b.Origin, b.SizeX, b.SizeZ))
            {
                if (!_grid.InBounds(c)) continue;
                if (field[_grid.Index(c.X, c.Z)]) return true;
            }
            return false;
        }

        /// <summary>
        /// Whether a farm tile can draw irrigation water. Separate from the drinking supply:
        /// irrigation comes from wells and river pumps, which reach fields directly.
        /// </summary>
        public bool HasIrrigation(Coord c)
        {
            return IsWatered(c);
        }

        /// <summary>Overlay colour for the power, water or sewage view.</summary>
        public Color OverlayColor(Coord c, bool[] field, Color served, Color unserved)
        {
            if (!_grid.InBounds(c)) return new Color(0, 0, 0, 0);
            Tile t = _grid.Get(c);
            if (t.IsWater) return new Color(0, 0, 0, 0);

            bool relevant = t.BuildingId >= 0 || t.Zone != ZoneType.None || _roads.HasRoad(c);
            if (!relevant) return new Color(0, 0, 0, 0);

            Color c2 = field[_grid.Index(c.X, c.Z)] ? served : unserved;
            c2.a = 0.55f;
            return c2;
        }

        public bool[] PowerField { get { return _poweredTiles; } }
        public bool[] WaterField { get { return _wateredTiles; } }
        public bool[] SewageField { get { return _seweredTiles; } }
    }
}
