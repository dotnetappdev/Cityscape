using System.Collections.Generic;
using UnityEngine;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Buildings
{
    public enum RoadClass : byte
    {
        None = 0,
        Footpath = 1,
        Dirt = 2,
        Street = 3,
        Avenue = 4,
        Highway = 5,
        Bridge = 6
    }

    /// <summary>
    /// Roads: the data, the geometry and the graph the traffic drives on.
    ///
    /// Each tile stores a class and a four-bit connection mask, and the mesh for a tile is
    /// chosen from that mask - so dragging a road automatically produces corners, T-junctions
    /// and crossroads without the player placing a single special piece.
    /// </summary>
    public sealed class RoadNetwork : MonoBehaviour
    {
        private const int ChunkSize = 24;
        private const float SurfaceLift = 0.045f;

        private WorldGrid _grid;
        private RoadClass[] _class;
        private byte[] _mask;
        private float[] _wear;          // 0-1, rises with traffic, used for the worn look
        private float[] _traffic;       // smoothed traffic volume per tile, for the overlay

        private GameObject[] _chunkObjects;
        private Mesh[] _chunkMeshes;
        private int _chunksX, _chunksZ;
        private readonly MeshBuilder _builder = new MeshBuilder();
        private readonly Queue<int> _dirty = new Queue<int>();
        private readonly HashSet<int> _dirtySet = new HashSet<int>();

        public int TileCount { get; private set; }

        public void Initialise(WorldGrid grid)
        {
            _grid = grid;
            int n = grid.Width * grid.Depth;
            _class = new RoadClass[n];
            _mask = new byte[n];
            _wear = new float[n];
            _traffic = new float[n];

            _chunksX = Mathf.CeilToInt(grid.Width / (float)ChunkSize);
            _chunksZ = Mathf.CeilToInt(grid.Depth / (float)ChunkSize);
            _chunkObjects = new GameObject[_chunksX * _chunksZ];
            _chunkMeshes = new Mesh[_chunksX * _chunksZ];

            for (int cz = 0; cz < _chunksZ; cz++)
            {
                for (int cx = 0; cx < _chunksX; cx++)
                {
                    int i = cz * _chunksX + cx;
                    var go = new GameObject(string.Format("RoadChunk_{0}_{1}", cx, cz));
                    go.transform.SetParent(transform, false);

                    var filter = go.AddComponent<MeshFilter>();
                    var mr = go.AddComponent<MeshRenderer>();
                    mr.sharedMaterial = MaterialLibrary.Opaque;
                    mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;

                    _chunkMeshes[i] = new Mesh { name = "RoadMesh" };
                    filter.sharedMesh = _chunkMeshes[i];
                    _chunkObjects[i] = go;
                    mr.enabled = false;
                }
            }
        }

        // ---- Queries -------------------------------------------------------------------

        public RoadClass ClassAt(Coord c)
        {
            return _grid.InBounds(c) ? _class[_grid.Index(c.X, c.Z)] : RoadClass.None;
        }

        public bool HasRoad(Coord c)
        {
            return ClassAt(c) != RoadClass.None;
        }

        /// <summary>Footpaths carry people but not cars.</summary>
        public bool IsDrivable(Coord c)
        {
            RoadClass rc = ClassAt(c);
            return rc >= RoadClass.Dirt;
        }

        public bool IsWalkable(Coord c)
        {
            return ClassAt(c) != RoadClass.None;
        }

        /// <summary>Tiles per second a vehicle may travel on this class of road.</summary>
        public float SpeedLimit(Coord c)
        {
            switch (ClassAt(c))
            {
                case RoadClass.Dirt: return 1.6f;
                case RoadClass.Street: return 2.6f;
                case RoadClass.Avenue: return 3.8f;
                case RoadClass.Highway: return 6.0f;
                case RoadClass.Bridge: return 2.6f;
                default: return 1.0f;
            }
        }

        /// <summary>How many vehicles a tile can carry before it congests.</summary>
        public float Capacity(Coord c)
        {
            switch (ClassAt(c))
            {
                case RoadClass.Dirt: return 6f;
                case RoadClass.Street: return 14f;
                case RoadClass.Avenue: return 34f;
                case RoadClass.Highway: return 70f;
                case RoadClass.Bridge: return 14f;
                default: return 1f;
            }
        }

        /// <summary>Highways have no frontage, so buildings cannot use one as their access road.</summary>
        public bool AllowsFrontage(Coord c)
        {
            RoadClass rc = ClassAt(c);
            return rc >= RoadClass.Dirt && rc != RoadClass.Highway;
        }

        public float TrafficAt(Coord c)
        {
            return _grid.InBounds(c) ? _traffic[_grid.Index(c.X, c.Z)] : 0f;
        }

        public float CongestionAt(Coord c)
        {
            if (!HasRoad(c)) return 0f;
            return Mathf.Clamp01(TrafficAt(c) / Mathf.Max(1f, Capacity(c)));
        }

        /// <summary>Called by the agent manager as vehicles pass over a tile.</summary>
        public void ReportTraffic(Coord c, float amount)
        {
            if (!_grid.InBounds(c)) return;
            int i = _grid.Index(c.X, c.Z);
            _traffic[i] += amount;
            _wear[i] = Mathf.Min(1f, _wear[i] + amount * 0.0006f);
        }

        /// <summary>Exponential decay so traffic readings reflect "recently", not "ever".</summary>
        public void DecayTraffic(float deltaTime)
        {
            float k = Mathf.Exp(-deltaTime * 0.6f);
            for (int i = 0; i < _traffic.Length; i++)
                if (_traffic[i] > 0.0001f) _traffic[i] *= k;
        }

        // ---- Editing --------------------------------------------------------------------

        /// <summary>
        /// Places one tile of road. Returns false if nothing changed, so the caller can avoid
        /// charging the player for a no-op.
        /// </summary>
        public bool Place(Coord c, RoadClass roadClass)
        {
            if (!_grid.InBounds(c)) return false;

            ref Tile tile = ref _grid.At(c.X, c.Z);

            // Bridges are the only thing that may cross water.
            bool overWater = tile.IsWater;
            if (overWater && roadClass != RoadClass.Bridge) return false;
            if ((tile.Flags & TileFlags.Blocked) != 0 && !overWater) return false;
            if (tile.BuildingId >= 0) return false;

            int i = _grid.Index(c.X, c.Z);
            if (_class[i] == roadClass) return false;

            bool wasEmpty = _class[i] == RoadClass.None;
            _class[i] = roadClass;
            _wear[i] = 0f;

            tile.Flags |= TileFlags.Road;
            if (roadClass == RoadClass.Bridge) tile.Flags |= TileFlags.Bridge;
            tile.RoadId = i;
            if (wasEmpty) TileCount++;

            RefreshMasksAround(c);
            return true;
        }

        public bool Remove(Coord c)
        {
            if (!_grid.InBounds(c)) return false;
            int i = _grid.Index(c.X, c.Z);
            if (_class[i] == RoadClass.None) return false;

            _class[i] = RoadClass.None;
            _wear[i] = 0f;
            _traffic[i] = 0f;
            TileCount--;

            ref Tile tile = ref _grid.At(c.X, c.Z);
            tile.Flags &= ~(TileFlags.Road | TileFlags.Bridge);
            tile.RoadId = -1;

            RefreshMasksAround(c);
            return true;
        }

        /// <summary>Recomputes the connection mask for a tile and its four neighbours.</summary>
        private void RefreshMasksAround(Coord c)
        {
            RefreshMask(c);
            for (int i = 0; i < GridMath.Neighbors4.Length; i++)
                RefreshMask(c + GridMath.Neighbors4[i]);
            MarkDirty(c);
        }

        private void RefreshMask(Coord c)
        {
            if (!_grid.InBounds(c)) return;
            int i = _grid.Index(c.X, c.Z);
            if (_class[i] == RoadClass.None) { _mask[i] = 0; return; }

            byte mask = 0;
            for (int d = 0; d < 4; d++)
            {
                Coord n = c + GridMath.Neighbors4[d];
                if (HasRoad(n)) mask |= (byte)(1 << d);
            }
            _mask[i] = mask;
            MarkDirty(c);
        }

        private void MarkDirty(Coord c)
        {
            if (_chunkObjects == null || !_grid.InBounds(c)) return;
            int cx = Mathf.Clamp(c.X / ChunkSize, 0, _chunksX - 1);
            int cz = Mathf.Clamp(c.Z / ChunkSize, 0, _chunksZ - 1);
            int index = cz * _chunksX + cx;
            if (_dirtySet.Add(index)) _dirty.Enqueue(index);
        }

        private void LateUpdate()
        {
            int budget = 3;
            while (_dirty.Count > 0 && budget-- > 0)
            {
                int index = _dirty.Dequeue();
                _dirtySet.Remove(index);
                RebuildChunk(index);
            }
        }

        // ---- Geometry --------------------------------------------------------------------

        private void RebuildChunk(int index)
        {
            int cx = index % _chunksX;
            int cz = index / _chunksX;
            int minX = cx * ChunkSize, minZ = cz * ChunkSize;
            int maxX = Mathf.Min(minX + ChunkSize, _grid.Width);
            int maxZ = Mathf.Min(minZ + ChunkSize, _grid.Depth);

            _builder.Clear();
            _builder.FaceShading = false;
            bool any = false;

            for (int z = minZ; z < maxZ; z++)
            {
                for (int x = minX; x < maxX; x++)
                {
                    int i = _grid.Index(x, z);
                    RoadClass rc = _class[i];
                    if (rc == RoadClass.None) continue;

                    any = true;
                    BuildTile(new Coord(x, z), rc, _mask[i], _wear[i]);
                }
            }

            _builder.ToMesh(_chunkMeshes[index]);
            _builder.FaceShading = true;
            _chunkObjects[index].GetComponent<MeshRenderer>().enabled = any;
        }

        private void BuildTile(Coord c, RoadClass rc, byte mask, float wear)
        {
            float y = _grid.Get(c).Height + SurfaceLift;

            // Bridges sit on the water surface on piers instead of the riverbed.
            if (rc == RoadClass.Bridge)
            {
                y = _grid.GetWaterLevel(c.X, c.Z) + 0.55f;
                BuildBridgeStructure(c, y);
            }

            Vector3 centre = GridMath.TileCenter(c, y);
            Color surface = SurfaceColor(rc, wear);

            float width = SurfaceWidth(rc);

            // The carriageway itself: a full tile for a crossroads, otherwise arms towards each
            // connected neighbour plus a central patch.
            _builder.AddFlatQuad(centre, width, width, surface);

            for (int d = 0; d < 4; d++)
            {
                if ((mask & (1 << d)) == 0) continue;
                Coord n = c + GridMath.Neighbors4[d];
                float ny = _grid.InBounds(n) ? NeighbourSurfaceY(n) : y;

                Vector3 dir = new Vector3(GridMath.Neighbors4[d].X, 0f, GridMath.Neighbors4[d].Z);
                Vector3 perp = new Vector3(-dir.z, 0f, dir.x);
                float half = width * 0.5f;

                Vector3 inner = centre + dir * half;
                Vector3 outer = centre + dir * 0.5f;
                outer.y = Mathf.Lerp(y, ny, 0.5f);

                _builder.AddQuad(
                    inner - perp * half, inner + perp * half,
                    outer + perp * half, outer - perp * half,
                    surface);
            }

            BuildMarkings(c, rc, mask, centre, width);
            BuildKerbs(c, rc, mask, centre, width, y);
        }

        private float NeighbourSurfaceY(Coord n)
        {
            RoadClass nrc = ClassAt(n);
            if (nrc == RoadClass.Bridge) return _grid.GetWaterLevel(n.X, n.Z) + 0.55f;
            return _grid.Get(n).Height + SurfaceLift;
        }

        private static float SurfaceWidth(RoadClass rc)
        {
            switch (rc)
            {
                case RoadClass.Footpath: return 0.4f;
                case RoadClass.Dirt: return 0.68f;
                case RoadClass.Street: return 0.8f;
                case RoadClass.Avenue: return 0.94f;
                case RoadClass.Highway: return 1.0f;
                case RoadClass.Bridge: return 0.8f;
                default: return 0.8f;
            }
        }

        private static Color SurfaceColor(RoadClass rc, float wear)
        {
            switch (rc)
            {
                case RoadClass.Footpath: return Palette.Hex("B0A890");
                case RoadClass.Dirt: return Color.Lerp(Palette.Hex("8A7352"), Palette.Hex("6E5B40"), wear);
                case RoadClass.Avenue: return Color.Lerp(Palette.Asphalt, Palette.AsphaltWorn, wear);
                case RoadClass.Highway: return Color.Lerp(Palette.Hex("32363B"), Palette.AsphaltWorn, wear);
                default: return Color.Lerp(Palette.Asphalt, Palette.AsphaltWorn, wear);
            }
        }

        /// <summary>Centre lines, lane dividers and junction markings.</summary>
        private void BuildMarkings(Coord c, RoadClass rc, byte mask, Vector3 centre, float width)
        {
            if (rc == RoadClass.Footpath || rc == RoadClass.Dirt) return;

            Vector3 up = new Vector3(0f, 0.012f, 0f);
            Color paint = Palette.RoadMarking;

            bool ns = (mask & (1 << 1)) != 0 || (mask & (1 << 3)) != 0;
            bool ew = (mask & (1 << 0)) != 0 || (mask & (1 << 2)) != 0;
            bool junction = ns && ew;

            if (junction)
            {
                // Stop lines rather than a centre line through the middle of a junction.
                for (int d = 0; d < 4; d++)
                {
                    if ((mask & (1 << d)) == 0) continue;
                    Vector3 dir = new Vector3(GridMath.Neighbors4[d].X, 0f, GridMath.Neighbors4[d].Z);
                    Vector3 perp = new Vector3(-dir.z, 0f, dir.x);
                    Vector3 p = centre + up + dir * (width * 0.46f);
                    _builder.AddQuad(
                        p - perp * (width * 0.46f) - dir * 0.03f,
                        p + perp * (width * 0.46f) - dir * 0.03f,
                        p + perp * (width * 0.46f) + dir * 0.03f,
                        p - perp * (width * 0.46f) + dir * 0.03f,
                        paint);
                }
                return;
            }

            // Dashed centre line along the road's axis.
            bool alongX = ew;
            int dashes = rc == RoadClass.Highway ? 3 : 2;
            float dashLen = 0.9f / (dashes * 2f);

            for (int i = 0; i < dashes; i++)
            {
                float offset = -0.45f + (i * 2 + 0.5f) * dashLen;
                Vector3 p = centre + up + (alongX ? new Vector3(offset, 0f, 0f) : new Vector3(0f, 0f, offset));
                _builder.AddFlatQuad(p, alongX ? dashLen : 0.05f, alongX ? 0.05f : dashLen, paint);
            }

            // Avenues get a planted median; highways get solid edge lines.
            if (rc == RoadClass.Avenue)
            {
                Vector3 p = centre + up;
                _builder.AddFlatQuad(p, alongX ? 1f : 0.14f, alongX ? 0.14f : 1f, Palette.Hex("4A7A3A"));
            }
            else if (rc == RoadClass.Highway)
            {
                float edge = width * 0.42f;
                Vector3 a = centre + up + (alongX ? new Vector3(0f, 0f, edge) : new Vector3(edge, 0f, 0f));
                Vector3 b = centre + up + (alongX ? new Vector3(0f, 0f, -edge) : new Vector3(-edge, 0f, 0f));
                _builder.AddFlatQuad(a, alongX ? 1f : 0.045f, alongX ? 0.045f : 1f, paint);
                _builder.AddFlatQuad(b, alongX ? 1f : 0.045f, alongX ? 0.045f : 1f, paint);
            }
        }

        /// <summary>Raised pavements on the sides of a street that have no road neighbour.</summary>
        private void BuildKerbs(Coord c, RoadClass rc, byte mask, Vector3 centre, float width, float y)
        {
            if (rc == RoadClass.Dirt || rc == RoadClass.Footpath || rc == RoadClass.Highway) return;

            float half = width * 0.5f;
            float kerbW = (1f - width) * 0.5f;
            if (kerbW <= 0.02f) return;

            for (int d = 0; d < 4; d++)
            {
                if ((mask & (1 << d)) != 0) continue;   // there is road this way, so no kerb

                Vector3 dir = new Vector3(GridMath.Neighbors4[d].X, 0f, GridMath.Neighbors4[d].Z);
                Vector3 pos = centre + dir * (half + kerbW * 0.5f);

                _builder.AddGroundedBox(
                    new Vector3(pos.x, y - 0.02f, pos.z),
                    new Vector3(
                        Mathf.Abs(dir.x) > 0.5f ? kerbW : 1f,
                        0.07f,
                        Mathf.Abs(dir.z) > 0.5f ? kerbW : 1f),
                    Palette.Pavement);
            }
        }

        /// <summary>Piers and parapets so a bridge reads as a structure rather than a floating strip.</summary>
        private void BuildBridgeStructure(Coord c, float deckY)
        {
            float bed = _grid.Get(c).Height;
            Vector3 centre = GridMath.TileCenter(c, deckY);

            // Deck slab.
            _builder.AddBox(centre + new Vector3(0f, -0.09f, 0f), new Vector3(0.9f, 0.12f, 1f), Palette.Concrete);

            // Parapets along the sides with no road neighbour across the span.
            bool alongX = HasRoad(c + new Coord(1, 0)) || HasRoad(c + new Coord(-1, 0));
            if (alongX)
            {
                _builder.AddBox(centre + new Vector3(0f, 0.12f, 0.46f), new Vector3(1f, 0.22f, 0.07f), Palette.Concrete);
                _builder.AddBox(centre + new Vector3(0f, 0.12f, -0.46f), new Vector3(1f, 0.22f, 0.07f), Palette.Concrete);
            }
            else
            {
                _builder.AddBox(centre + new Vector3(0.46f, 0.12f, 0f), new Vector3(0.07f, 0.22f, 1f), Palette.Concrete);
                _builder.AddBox(centre + new Vector3(-0.46f, 0.12f, 0f), new Vector3(0.07f, 0.22f, 1f), Palette.Concrete);
            }

            // A pier every few tiles, down to the bed.
            if (((c.X * 7 + c.Z * 13) % 3) == 0)
            {
                float height = deckY - bed;
                if (height > 0.2f)
                    _builder.AddCylinder(new Vector3(centre.x, bed, centre.z), 0.17f, 0.15f, height - 0.1f, 8,
                                         Palette.ConcreteDark, false);
            }
        }

        // ---- Graph for the pathfinder -----------------------------------------------------

        /// <summary>
        /// Cost of moving onto a tile, in seconds. Congestion makes a tile expensive, which is
        /// what makes traffic route around a jam instead of queueing into it forever.
        /// </summary>
        public float TraversalCost(Coord c, bool onFoot)
        {
            if (!HasRoad(c)) return float.PositiveInfinity;
            if (onFoot) return 1f / 0.9f;
            if (!IsDrivable(c)) return float.PositiveInfinity;

            float speed = SpeedLimit(c);
            float congestion = CongestionAt(c);
            return 1f / Mathf.Max(0.2f, speed * (1f - congestion * 0.75f));
        }

        public void ForEachNeighbour(Coord c, bool onFoot, System.Action<Coord> visit)
        {
            for (int d = 0; d < 4; d++)
            {
                Coord n = c + GridMath.Neighbors4[d];
                if (!_grid.InBounds(n)) continue;
                if (onFoot ? IsWalkable(n) : IsDrivable(n)) visit(n);
            }
        }

        /// <summary>Height of the driving surface, so agents sit on bridges rather than in rivers.</summary>
        public float SurfaceY(Coord c)
        {
            if (ClassAt(c) == RoadClass.Bridge) return _grid.GetWaterLevel(c.X, c.Z) + 0.55f;
            return _grid.Get(c).Height + SurfaceLift;
        }

        // ---- Persistence -----------------------------------------------------------------

        /// <summary>Raw class per tile, for the save system. Index with <c>WorldGrid.Index</c>.</summary>
        public RoadClass[] RawClasses { get { return _class; } }

        /// <summary>Wear quantised to a byte. Purely cosmetic, so a byte is plenty.</summary>
        public byte[] WearAsBytes()
        {
            var result = new byte[_wear.Length];
            for (int i = 0; i < _wear.Length; i++)
                result[i] = (byte)Mathf.Clamp(Mathf.RoundToInt(_wear[i] * 255f), 0, 255);
            return result;
        }

        /// <summary>
        /// Rebuilds the whole network from saved data. Connection masks are *not* stored - they
        /// are derived from which neighbours have road, so recomputing them here means a save can
        /// never contain a mask that disagrees with the roads around it.
        /// </summary>
        public void RestoreFrom(byte[] classes, byte[] wear)
        {
            if (classes == null) return;

            TileCount = 0;

            for (int i = 0; i < _class.Length; i++)
            {
                RoadClass rc = i < classes.Length ? (RoadClass)classes[i] : RoadClass.None;
                _class[i] = rc;
                _wear[i] = (wear != null && i < wear.Length) ? wear[i] / 255f : 0f;
                _traffic[i] = 0f;

                int x = i % _grid.Width;
                int z = i / _grid.Width;
                ref Tile tile = ref _grid.At(x, z);

                if (rc == RoadClass.None)
                {
                    tile.Flags &= ~(TileFlags.Road | TileFlags.Bridge);
                    tile.RoadId = -1;
                }
                else
                {
                    tile.Flags |= TileFlags.Road;
                    if (rc == RoadClass.Bridge) tile.Flags |= TileFlags.Bridge;
                    tile.RoadId = i;
                    TileCount++;
                }
            }

            // Second pass, once every tile knows whether it has road.
            for (int z = 0; z < _grid.Depth; z++)
                for (int x = 0; x < _grid.Width; x++)
                    RefreshMask(new Coord(x, z));

            for (int i = 0; i < _chunkObjects.Length; i++)
                if (_dirtySet.Add(i)) _dirty.Enqueue(i);
        }

        /// <summary>Removes every road. Called before loading into a running game.</summary>
        public void ClearAll()
        {
            RestoreFrom(new byte[_class.Length], null);
        }

        public static RoadClass ClassForTool(string buildingId)
        {
            switch (buildingId)
            {
                case "road_dirt": return RoadClass.Dirt;
                case "road_street": return RoadClass.Street;
                case "road_avenue": return RoadClass.Avenue;
                case "road_highway": return RoadClass.Highway;
                case "road_bridge": return RoadClass.Bridge;
                case "path_foot": return RoadClass.Footpath;
                default: return RoadClass.None;
            }
        }
    }
}
