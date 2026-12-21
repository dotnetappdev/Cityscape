using UnityEngine;
using Cityscape.Util;

namespace Cityscape.World
{
    public enum TerrainType : byte
    {
        DeepWater = 0,
        ShallowWater = 1,
        Beach = 2,
        Grass = 3,
        Meadow = 4,
        Forest = 5,
        Soil = 6,
        Rock = 7,
        Snow = 8,
        Riverbank = 9
    }

    /// <summary>
    /// What the player has painted on a tile. Zones are demand-driven: the player paints
    /// intent, and the simulation grows the actual buildings when demand and services allow.
    /// </summary>
    public enum ZoneType : byte
    {
        None = 0,
        ResidentialLow = 1,
        ResidentialMedium = 2,
        ResidentialHigh = 3,
        CommercialLow = 4,
        CommercialHigh = 5,
        Industrial = 6,
        Farmland = 7,
        Park = 8,
        Office = 9
    }

    [System.Flags]
    public enum TileFlags : ushort
    {
        None = 0,
        Water = 1 << 0,
        River = 1 << 1,
        Coast = 1 << 2,
        Road = 1 << 3,
        Occupied = 1 << 4,
        Powered = 1 << 5,
        Watered = 1 << 6,
        Sewered = 1 << 7,
        Blocked = 1 << 8,     // cliff, protected land
        Irrigated = 1 << 9,
        Bridge = 1 << 10,
        Runway = 1 << 11
    }

    /// <summary>
    /// One tile of the map. Deliberately a struct in a flat array: the simulation sweeps the
    /// whole grid several times a second and this keeps it in cache instead of chasing pointers
    /// across a few hundred thousand heap objects.
    /// </summary>
    public struct Tile
    {
        public float Height;          // world-space Y at the tile centre
        public TerrainType Terrain;
        public ZoneType Zone;
        public TileFlags Flags;
        public byte Fertility;        // 0-255, drives crop yield
        public byte TreeDensity;      // 0-255, scenery + lumber
        public int BuildingId;        // index into BuildingRegistry, or -1
        public int RoadId;            // index into RoadNetwork, or -1

        public bool IsWater { get { return (Flags & TileFlags.Water) != 0; } }
        public bool HasRoad { get { return (Flags & TileFlags.Road) != 0; } }
        public bool IsOccupied { get { return (Flags & TileFlags.Occupied) != 0; } }
        public bool IsBuildable
        {
            get
            {
                return (Flags & (TileFlags.Water | TileFlags.Blocked | TileFlags.Occupied)) == 0;
            }
        }
    }

    /// <summary>
    /// The map itself. Holds per-tile data plus the corner heightmap the terrain mesh is built
    /// from. Tile (x,z) spans world x..x+1 / z..z+1 and its corners are heightmap samples
    /// (x,z) through (x+1,z+1), so the mesh and the simulation never disagree about where the
    /// ground is.
    /// </summary>
    public sealed class WorldGrid
    {
        public readonly int Width;
        public readonly int Depth;
        public readonly int Seed;

        /// <summary>Height at sea level. Anything below this that is connected to the edge is ocean.</summary>
        public const float SeaLevel = 0f;

        private readonly Tile[] _tiles;
        private readonly float[] _corners;      // (Width+1) * (Depth+1)
        private readonly float[] _waterLevel;   // surface height of the water body on each tile

        public WorldGrid(int width, int depth, int seed)
        {
            Width = Mathf.Max(16, width);
            Depth = Mathf.Max(16, depth);
            Seed = seed;
            _tiles = new Tile[Width * Depth];
            _corners = new float[(Width + 1) * (Depth + 1)];
            _waterLevel = new float[Width * Depth];

            for (int i = 0; i < _tiles.Length; i++)
            {
                _tiles[i].BuildingId = -1;
                _tiles[i].RoadId = -1;
                _tiles[i].Terrain = TerrainType.Grass;
            }
        }

        // ---- Bounds --------------------------------------------------------------------

        public bool InBounds(int x, int z)
        {
            return x >= 0 && z >= 0 && x < Width && z < Depth;
        }

        public bool InBounds(Coord c)
        {
            return InBounds(c.X, c.Z);
        }

        public bool InBounds(Coord origin, int sizeX, int sizeZ)
        {
            return origin.X >= 0 && origin.Z >= 0 &&
                   origin.X + sizeX <= Width && origin.Z + sizeZ <= Depth;
        }

        public int Index(int x, int z)
        {
            return z * Width + x;
        }

        // ---- Tile access ---------------------------------------------------------------

        /// <summary>By-reference tile access so callers can mutate in place without a copy.</summary>
        public ref Tile At(int x, int z)
        {
            return ref _tiles[z * Width + x];
        }

        public ref Tile At(Coord c)
        {
            return ref _tiles[c.Z * Width + c.X];
        }

        /// <summary>Safe read that returns a default tile outside the map.</summary>
        public Tile Get(int x, int z)
        {
            if (!InBounds(x, z))
            {
                Tile outside = new Tile();
                outside.BuildingId = -1;
                outside.RoadId = -1;
                outside.Flags = TileFlags.Blocked;
                return outside;
            }
            return _tiles[z * Width + x];
        }

        public Tile Get(Coord c)
        {
            return Get(c.X, c.Z);
        }

        public Tile[] RawTiles { get { return _tiles; } }

        // ---- Heightmap -----------------------------------------------------------------

        public float GetCorner(int x, int z)
        {
            x = Mathf.Clamp(x, 0, Width);
            z = Mathf.Clamp(z, 0, Depth);
            return _corners[z * (Width + 1) + x];
        }

        public void SetCorner(int x, int z, float height)
        {
            if (x < 0 || z < 0 || x > Width || z > Depth) return;
            _corners[z * (Width + 1) + x] = height;
        }

        public float[] RawCorners { get { return _corners; } }

        /// <summary>
        /// Height of the water surface covering a tile. Oceans sit at sea level, but a hill
        /// lake or a river running down a valley has its own surface height, so each water
        /// tile carries its own rather than sharing one global plane.
        /// </summary>
        public float GetWaterLevel(int x, int z)
        {
            return InBounds(x, z) ? _waterLevel[z * Width + x] : SeaLevel;
        }

        public float GetWaterLevel(Coord c)
        {
            return GetWaterLevel(c.X, c.Z);
        }

        public void SetWaterLevel(int x, int z, float level)
        {
            if (!InBounds(x, z)) return;
            _waterLevel[z * Width + x] = level;
        }

        public float[] RawWaterLevels { get { return _waterLevel; } }

        /// <summary>How deep the water is over a tile, or 0 on dry land.</summary>
        public float WaterDepthAt(int x, int z)
        {
            if (!InBounds(x, z)) return 0f;
            Tile t = _tiles[z * Width + x];
            if (!t.IsWater) return 0f;
            return Mathf.Max(0f, _waterLevel[z * Width + x] - t.Height);
        }

        /// <summary>
        /// Recomputes every tile's centre height from its four corners. Called after terrain
        /// generation and after any terraforming the player does.
        /// </summary>
        public void RebuildTileHeights()
        {
            for (int z = 0; z < Depth; z++)
            {
                for (int x = 0; x < Width; x++)
                {
                    float h = (GetCorner(x, z) + GetCorner(x + 1, z) +
                               GetCorner(x, z + 1) + GetCorner(x + 1, z + 1)) * 0.25f;
                    _tiles[z * Width + x].Height = h;
                }
            }
        }

        /// <summary>
        /// Bilinear height at any world position - agents use this to stay glued to the ground
        /// as they walk and drive between tile centres.
        /// </summary>
        public float SampleHeight(float worldX, float worldZ)
        {
            float fx = Mathf.Clamp(worldX, 0f, Width);
            float fz = Mathf.Clamp(worldZ, 0f, Depth);
            int x0 = Mathf.FloorToInt(fx);
            int z0 = Mathf.FloorToInt(fz);
            float tx = fx - x0;
            float tz = fz - z0;

            float h00 = GetCorner(x0, z0);
            float h10 = GetCorner(x0 + 1, z0);
            float h01 = GetCorner(x0, z0 + 1);
            float h11 = GetCorner(x0 + 1, z0 + 1);

            return Mathf.Lerp(Mathf.Lerp(h00, h10, tx), Mathf.Lerp(h01, h11, tx), tz);
        }

        public float SampleHeight(Vector3 world)
        {
            return SampleHeight(world.x, world.z);
        }

        /// <summary>Steepest height difference across a tile - used to block building on cliffs.</summary>
        public float SlopeAt(int x, int z)
        {
            float a = GetCorner(x, z);
            float b = GetCorner(x + 1, z);
            float c = GetCorner(x, z + 1);
            float d = GetCorner(x + 1, z + 1);
            float min = Mathf.Min(Mathf.Min(a, b), Mathf.Min(c, d));
            float max = Mathf.Max(Mathf.Max(a, b), Mathf.Max(c, d));
            return max - min;
        }

        /// <summary>Largest slope anywhere under a footprint - placement validation uses this.</summary>
        public float MaxSlopeInFootprint(Coord origin, int sizeX, int sizeZ)
        {
            float worst = 0f;
            float lowest = float.MaxValue;
            float highest = float.MinValue;

            for (int z = origin.Z; z <= origin.Z + sizeZ; z++)
            {
                for (int x = origin.X; x <= origin.X + sizeX; x++)
                {
                    float h = GetCorner(x, z);
                    if (h < lowest) lowest = h;
                    if (h > highest) highest = h;
                }
            }
            worst = highest - lowest;
            return worst;
        }

        /// <summary>
        /// Flattens a footprint to one height - what the construction system does before a
        /// building goes up, so nothing floats or sinks into a hillside.
        /// </summary>
        public float LevelFootprint(Coord origin, int sizeX, int sizeZ)
        {
            float sum = 0f;
            int count = 0;
            for (int z = origin.Z; z <= origin.Z + sizeZ; z++)
            {
                for (int x = origin.X; x <= origin.X + sizeX; x++)
                {
                    sum += GetCorner(x, z);
                    count++;
                }
            }
            float target = count > 0 ? sum / count : 0f;

            for (int z = origin.Z; z <= origin.Z + sizeZ; z++)
                for (int x = origin.X; x <= origin.X + sizeX; x++)
                    SetCorner(x, z, target);

            for (int z = origin.Z - 1; z <= origin.Z + sizeZ + 1; z++)
                for (int x = origin.X - 1; x <= origin.X + sizeX + 1; x++)
                    if (InBounds(x, z))
                    {
                        float h = (GetCorner(x, z) + GetCorner(x + 1, z) +
                                   GetCorner(x, z + 1) + GetCorner(x + 1, z + 1)) * 0.25f;
                        At(x, z).Height = h;
                    }

            return target;
        }

        // ---- Queries the simulation leans on --------------------------------------------

        public bool IsWaterAdjacent(Coord c)
        {
            for (int i = 0; i < GridMath.Neighbors4.Length; i++)
            {
                Coord n = c + GridMath.Neighbors4[i];
                if (InBounds(n) && Get(n).IsWater) return true;
            }
            return false;
        }

        public bool IsRoadAdjacent(Coord c)
        {
            for (int i = 0; i < GridMath.Neighbors4.Length; i++)
            {
                Coord n = c + GridMath.Neighbors4[i];
                if (InBounds(n) && Get(n).HasRoad) return true;
            }
            return false;
        }

        /// <summary>The adjacent road tile, if any - buildings use it as their front door.</summary>
        public bool TryFindAdjacentRoad(Coord origin, int sizeX, int sizeZ, out Coord road)
        {
            for (int x = origin.X - 1; x <= origin.X + sizeX; x++)
            {
                if (TryRoad(new Coord(x, origin.Z - 1), out road)) return true;
                if (TryRoad(new Coord(x, origin.Z + sizeZ), out road)) return true;
            }
            for (int z = origin.Z - 1; z <= origin.Z + sizeZ; z++)
            {
                if (TryRoad(new Coord(origin.X - 1, z), out road)) return true;
                if (TryRoad(new Coord(origin.X + sizeX, z), out road)) return true;
            }
            road = Coord.Invalid;
            return false;
        }

        private bool TryRoad(Coord c, out Coord road)
        {
            if (InBounds(c) && Get(c).HasRoad)
            {
                road = c;
                return true;
            }
            road = Coord.Invalid;
            return false;
        }

        public void SetFlag(Coord c, TileFlags flag, bool on)
        {
            if (!InBounds(c)) return;
            if (on) At(c).Flags |= flag;
            else At(c).Flags &= ~flag;
        }

        public bool HasFlag(Coord c, TileFlags flag)
        {
            return InBounds(c) && (Get(c).Flags & flag) != 0;
        }
    }
}
