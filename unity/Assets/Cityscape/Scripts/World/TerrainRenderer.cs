using System.Collections.Generic;
using UnityEngine;
using Cityscape.Meshes;
using Cityscape.Util;

namespace Cityscape.World
{
    /// <summary>
    /// Turns the <see cref="WorldGrid"/> into geometry. The map is split into chunks so that
    /// bulldozing one tile rebuilds a few thousand triangles instead of a few million, and each
    /// chunk carries three layers: the ground, the water surface, and the zone/data overlay.
    /// </summary>
    public sealed class TerrainRenderer : MonoBehaviour
    {
        public const int ChunkSize = 24;

        private WorldGrid _grid;
        private Chunk[] _chunks;
        private int _chunksX, _chunksZ;
        private readonly MeshBuilder _builder = new MeshBuilder();
        private readonly Queue<int> _dirtyChunks = new Queue<int>();
        private readonly HashSet<int> _dirtySet = new HashSet<int>();

        /// <summary>Which data layer the overlay is showing, if any.</summary>
        public OverlayMode Overlay = OverlayMode.None;

        /// <summary>Supplies the overlay colour for a tile. Set by the UI layer.</summary>
        public System.Func<Coord, OverlayMode, Color> OverlayColorProvider;

        /// <summary>Budget per frame so a big rebuild never stalls the game.</summary>
        public int MaxChunkRebuildsPerFrame = 2;

        private sealed class Chunk
        {
            public GameObject Root;
            public Mesh GroundMesh;
            public Mesh WaterMesh;
            public Mesh OverlayMesh;
            public MeshRenderer OverlayRenderer;
            public MeshRenderer WaterRenderer;
            public MeshCollider Collider;
            public int MinX, MinZ;
        }

        public enum OverlayMode
        {
            None = 0,
            Zones,
            Power,
            Water,
            Sewage,
            Pollution,
            LandValue,
            Fertility,
            Fire,
            Police,
            Education,
            Health,
            Traffic,
            Happiness
        }

        public void Initialise(WorldGrid grid)
        {
            _grid = grid;
            _chunksX = Mathf.CeilToInt(grid.Width / (float)ChunkSize);
            _chunksZ = Mathf.CeilToInt(grid.Depth / (float)ChunkSize);
            _chunks = new Chunk[_chunksX * _chunksZ];

            for (int cz = 0; cz < _chunksZ; cz++)
            {
                for (int cx = 0; cx < _chunksX; cx++)
                {
                    int i = cz * _chunksX + cx;
                    _chunks[i] = CreateChunk(cx, cz);
                    RebuildChunk(i);
                }
            }
        }

        private Chunk CreateChunk(int cx, int cz)
        {
            var chunk = new Chunk
            {
                MinX = cx * ChunkSize,
                MinZ = cz * ChunkSize,
                Root = new GameObject(string.Format("Chunk_{0}_{1}", cx, cz))
            };
            chunk.Root.transform.SetParent(transform, false);
            chunk.Root.isStatic = false;

            // Ground: collider lives here so the build tools can raycast the terrain.
            var groundFilter = chunk.Root.AddComponent<MeshFilter>();
            var groundRenderer = chunk.Root.AddComponent<MeshRenderer>();
            groundRenderer.sharedMaterial = MaterialLibrary.Opaque;
            groundRenderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.On;
            chunk.GroundMesh = new Mesh { name = "GroundMesh" };
            groundFilter.sharedMesh = chunk.GroundMesh;

            chunk.Collider = chunk.Root.AddComponent<MeshCollider>();
            chunk.Root.layer = LayerMask.NameToLayer("Default");

            // Water as a child so it can be transparent and still sort correctly.
            var waterGo = new GameObject("Water");
            waterGo.transform.SetParent(chunk.Root.transform, false);
            var waterFilter = waterGo.AddComponent<MeshFilter>();
            chunk.WaterRenderer = waterGo.AddComponent<MeshRenderer>();
            chunk.WaterRenderer.sharedMaterial = MaterialLibrary.Water;
            chunk.WaterRenderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            chunk.WaterMesh = new Mesh { name = "WaterMesh" };
            waterFilter.sharedMesh = chunk.WaterMesh;

            // Overlay sits just above the ground, hidden until a data view is switched on.
            var overlayGo = new GameObject("Overlay");
            overlayGo.transform.SetParent(chunk.Root.transform, false);
            var overlayFilter = overlayGo.AddComponent<MeshFilter>();
            chunk.OverlayRenderer = overlayGo.AddComponent<MeshRenderer>();
            chunk.OverlayRenderer.sharedMaterial = MaterialLibrary.ZoneOverlay;
            chunk.OverlayRenderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            chunk.OverlayRenderer.enabled = false;
            chunk.OverlayMesh = new Mesh { name = "OverlayMesh" };
            overlayFilter.sharedMesh = chunk.OverlayMesh;

            return chunk;
        }

        // ---- Dirty tracking --------------------------------------------------------------

        public void MarkTileDirty(Coord c)
        {
            MarkAreaDirty(c, 1, 1);
        }

        /// <summary>
        /// Marks the chunks touching a footprint. Tiles on a chunk seam affect their neighbour's
        /// edge vertices, so the bounds are padded by one tile.
        /// </summary>
        public void MarkAreaDirty(Coord origin, int sizeX, int sizeZ)
        {
            if (_chunks == null) return;

            int cx0 = Mathf.Clamp((origin.X - 1) / ChunkSize, 0, _chunksX - 1);
            int cx1 = Mathf.Clamp((origin.X + sizeX) / ChunkSize, 0, _chunksX - 1);
            int cz0 = Mathf.Clamp((origin.Z - 1) / ChunkSize, 0, _chunksZ - 1);
            int cz1 = Mathf.Clamp((origin.Z + sizeZ) / ChunkSize, 0, _chunksZ - 1);

            for (int cz = cz0; cz <= cz1; cz++)
                for (int cx = cx0; cx <= cx1; cx++)
                    EnqueueChunk(cz * _chunksX + cx);
        }

        public void MarkAllDirty()
        {
            if (_chunks == null) return;
            for (int i = 0; i < _chunks.Length; i++) EnqueueChunk(i);
        }

        private void EnqueueChunk(int index)
        {
            if (index < 0 || index >= _chunks.Length) return;
            if (_dirtySet.Add(index)) _dirtyChunks.Enqueue(index);
        }

        private void LateUpdate()
        {
            int budget = Mathf.Max(1, MaxChunkRebuildsPerFrame);
            while (_dirtyChunks.Count > 0 && budget-- > 0)
            {
                int index = _dirtyChunks.Dequeue();
                _dirtySet.Remove(index);
                RebuildChunk(index);
            }
        }

        // ---- Mesh building ----------------------------------------------------------------

        private void RebuildChunk(int index)
        {
            if (_chunks == null || index < 0 || index >= _chunks.Length) return;
            Chunk chunk = _chunks[index];
            if (chunk == null) return;

            BuildGround(chunk);
            BuildWater(chunk);
            BuildOverlay(chunk);
        }

        private void BuildGround(Chunk chunk)
        {
            _builder.Clear();
            _builder.FaceShading = false;   // the terrain is lit by the real sun, not baked

            int maxX = Mathf.Min(chunk.MinX + ChunkSize, _grid.Width);
            int maxZ = Mathf.Min(chunk.MinZ + ChunkSize, _grid.Depth);

            for (int z = chunk.MinZ; z < maxZ; z++)
            {
                for (int x = chunk.MinX; x < maxX; x++)
                {
                    float h00 = _grid.GetCorner(x, z);
                    float h10 = _grid.GetCorner(x + 1, z);
                    float h11 = _grid.GetCorner(x + 1, z + 1);
                    float h01 = _grid.GetCorner(x, z + 1);

                    Vector3 v00 = new Vector3(x, h00, z);
                    Vector3 v10 = new Vector3(x + 1, h10, z);
                    Vector3 v11 = new Vector3(x + 1, h11, z + 1);
                    Vector3 v01 = new Vector3(x, h01, z + 1);

                    Color color = GroundColor(x, z);

                    // Split along the shorter diagonal so slopes don't develop a visible bias.
                    if (Mathf.Abs(h00 - h11) <= Mathf.Abs(h10 - h01))
                    {
                        _builder.AddTriangle(v00, v10, v11, color);
                        _builder.AddTriangle(v00, v11, v01, color);
                    }
                    else
                    {
                        _builder.AddTriangle(v00, v10, v01, color);
                        _builder.AddTriangle(v10, v11, v01, color);
                    }
                }
            }

            _builder.ToMesh(chunk.GroundMesh);
            _builder.FaceShading = true;

            // Reassigning is what makes the collider pick up the new geometry.
            chunk.Collider.sharedMesh = null;
            chunk.Collider.sharedMesh = chunk.GroundMesh;
        }

        /// <summary>
        /// Flat-shaded colour per tile, blended from terrain type with a little variation from
        /// fertility and height so large grass areas are not a single flat green.
        /// </summary>
        private Color GroundColor(int x, int z)
        {
            Tile t = _grid.Get(x, z);
            float fertility = t.Fertility / 255f;

            Color c;
            switch (t.Terrain)
            {
                case TerrainType.DeepWater:
                case TerrainType.ShallowWater:
                    c = Palette.RiverBed;
                    break;
                case TerrainType.Beach:
                    c = Palette.Sand;
                    break;
                case TerrainType.Rock:
                    c = Color.Lerp(Palette.RockDark, Palette.Rock, Mathf.PerlinNoise(x * 0.3f, z * 0.3f));
                    break;
                case TerrainType.Snow:
                    c = Palette.Snow;
                    break;
                case TerrainType.Forest:
                    c = Color.Lerp(Palette.GrassLow, Palette.LeafPine, 0.35f);
                    break;
                case TerrainType.Meadow:
                    c = Color.Lerp(Palette.GrassHigh, Palette.FlowerYellow, 0.08f);
                    break;
                case TerrainType.Riverbank:
                    c = Color.Lerp(Palette.GrassHigh, Palette.SoilRich, 0.22f);
                    break;
                case TerrainType.Soil:
                    c = Palette.Soil;
                    break;
                default:
                    c = Color.Lerp(Palette.GrassDry, Palette.GrassHigh, fertility);
                    break;
            }

            // Farmland that has been zoned reads as turned soil even before a crop appears.
            if (t.Zone == ZoneType.Farmland && !t.IsWater)
                c = Color.Lerp(c, Palette.Soil, 0.55f);

            // Subtle per-tile mottling.
            float mottle = (Mathf.PerlinNoise(x * 0.17f + 3.1f, z * 0.17f - 1.7f) - 0.5f) * 0.07f;
            c = new Color(
                Mathf.Clamp01(c.r + mottle),
                Mathf.Clamp01(c.g + mottle),
                Mathf.Clamp01(c.b + mottle),
                1f);

            return c;
        }

        private void BuildWater(Chunk chunk)
        {
            _builder.Clear();
            _builder.FaceShading = false;

            int maxX = Mathf.Min(chunk.MinX + ChunkSize, _grid.Width);
            int maxZ = Mathf.Min(chunk.MinZ + ChunkSize, _grid.Depth);
            bool any = false;

            for (int z = chunk.MinZ; z < maxZ; z++)
            {
                for (int x = chunk.MinX; x < maxX; x++)
                {
                    Tile t = _grid.Get(x, z);
                    if (!t.IsWater) continue;

                    float level = _grid.GetWaterLevel(x, z);
                    any = true;

                    // The surface quad is averaged with its neighbours so adjoining water
                    // bodies at slightly different levels still meet seamlessly.
                    float l00 = AverageWaterLevel(x, z, level);
                    float l10 = AverageWaterLevel(x + 1, z, level);
                    float l11 = AverageWaterLevel(x + 1, z + 1, level);
                    float l01 = AverageWaterLevel(x, z + 1, level);

                    Color tint = Color.white;
                    _builder.AddQuad(
                        new Vector3(x, l01, z + 1),
                        new Vector3(x + 1, l11, z + 1),
                        new Vector3(x + 1, l10, z),
                        new Vector3(x, l00, z),
                        tint);
                }
            }

            _builder.ToMesh(chunk.WaterMesh);
            _builder.FaceShading = true;
            chunk.WaterRenderer.enabled = any;
        }

        /// <summary>Average of the water levels of the four tiles sharing a corner.</summary>
        private float AverageWaterLevel(int cornerX, int cornerZ, float fallback)
        {
            float sum = 0f;
            int count = 0;
            for (int dz = -1; dz <= 0; dz++)
            {
                for (int dx = -1; dx <= 0; dx++)
                {
                    int x = cornerX + dx, z = cornerZ + dz;
                    if (!_grid.InBounds(x, z)) continue;
                    if (!_grid.Get(x, z).IsWater) continue;
                    sum += _grid.GetWaterLevel(x, z);
                    count++;
                }
            }
            return count > 0 ? sum / count : fallback;
        }

        private void BuildOverlay(Chunk chunk)
        {
            if (Overlay == OverlayMode.None || OverlayColorProvider == null)
            {
                chunk.OverlayRenderer.enabled = false;
                return;
            }

            _builder.Clear();
            _builder.FaceShading = false;

            int maxX = Mathf.Min(chunk.MinX + ChunkSize, _grid.Width);
            int maxZ = Mathf.Min(chunk.MinZ + ChunkSize, _grid.Depth);
            bool any = false;
            const float lift = 0.06f;

            for (int z = chunk.MinZ; z < maxZ; z++)
            {
                for (int x = chunk.MinX; x < maxX; x++)
                {
                    Color c = OverlayColorProvider(new Coord(x, z), Overlay);
                    if (c.a <= 0.003f) continue;
                    any = true;

                    float h00 = _grid.GetCorner(x, z) + lift;
                    float h10 = _grid.GetCorner(x + 1, z) + lift;
                    float h11 = _grid.GetCorner(x + 1, z + 1) + lift;
                    float h01 = _grid.GetCorner(x, z + 1) + lift;

                    _builder.AddQuad(
                        new Vector3(x, h01, z + 1),
                        new Vector3(x + 1, h11, z + 1),
                        new Vector3(x + 1, h10, z),
                        new Vector3(x, h00, z),
                        c);
                }
            }

            _builder.ToMesh(chunk.OverlayMesh);
            _builder.FaceShading = true;
            chunk.OverlayRenderer.enabled = any;
        }

        /// <summary>Switches the data view and rebuilds every overlay mesh.</summary>
        public void SetOverlay(OverlayMode mode)
        {
            if (Overlay == mode) return;
            Overlay = mode;
            MarkAllDirty();
            MaxChunkRebuildsPerFrame = mode == OverlayMode.None ? 2 : 6;
        }

        /// <summary>Raycast target height, used when the mouse is over water rather than ground.</summary>
        public float SurfaceHeight(Coord c)
        {
            Tile t = _grid.Get(c);
            return t.IsWater ? _grid.GetWaterLevel(c.X, c.Z) : t.Height;
        }
    }
}
