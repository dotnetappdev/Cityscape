using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;

namespace Cityscape.World
{
    /// <summary>Knobs for map generation, surfaced in the new-city screen.</summary>
    [System.Serializable]
    public class TerrainSettings
    {
        public int Seed = 20261219;
        public int Width = 192;
        public int Depth = 192;

        [Tooltip("Vertical scale of the land in world units.")]
        public float HeightScale = 26f;

        [Tooltip("Fraction of the map taken by ocean along the seaward edge.")]
        [Range(0f, 0.6f)] public float OceanShare = 0.22f;

        [Range(0f, 1f)] public float MountainAmount = 0.45f;
        [Range(0f, 1f)] public float LakeAmount = 0.35f;

        [Tooltip("How many rivers to try to carve from the highlands to the sea.")]
        [Range(0, 8)] public int RiverCount = 3;

        [Range(0f, 1f)] public float ForestAmount = 0.5f;

        [Tooltip("Which map edge the ocean sits on.")]
        public int OceanEdge = 2; // 0=+X 1=+Z 2=-X 3=-Z
    }

    /// <summary>
    /// Builds a playable map: a coastline with bays, highlands inland, inland lakes, and
    /// rivers carved from the hills down to the sea. Fertility is derived from fresh water and
    /// flat ground, so the good farmland ends up in the river valleys - which is what pushes
    /// the player to settle there, the way Manor Lords does.
    /// </summary>
    public static class TerrainGenerator
    {
        private const float BeachBand = 0.9f;        // world units above sea level that stay sandy
        private const float RockHeight = 0.62f;      // fraction of HeightScale where rock takes over
        private const float SnowHeight = 0.85f;

        public static WorldGrid Generate(TerrainSettings settings)
        {
            if (settings == null) settings = new TerrainSettings();

            var grid = new WorldGrid(settings.Width, settings.Depth, settings.Seed);
            var rng = new Rng(settings.Seed);
            var landNoise = new Noise(settings.Seed);
            var mountainNoise = new Noise(settings.Seed + 7717);
            var lakeNoise = new Noise(settings.Seed + 4421);
            var forestNoise = new Noise(settings.Seed + 9133);
            var detailNoise = new Noise(settings.Seed + 2203);

            BuildHeightmap(grid, settings, landNoise, mountainNoise, detailNoise);
            grid.RebuildTileHeights();

            FloodFillOcean(grid);
            CarveLakes(grid, settings, lakeNoise);
            var rivers = CarveRivers(grid, settings, rng);

            grid.RebuildTileHeights();
            ClassifyTerrain(grid, settings, forestNoise, detailNoise);
            ComputeFertility(grid, settings, detailNoise);
            MarkCoast(grid);

            Debug.Log(string.Format(
                "[Cityscape] Map {0}x{1} seed {2}: {3} rivers carved, {4}% water.",
                grid.Width, grid.Depth, settings.Seed, rivers, Mathf.RoundToInt(WaterShare(grid) * 100f)));

            return grid;
        }

        // ---- Heightmap ------------------------------------------------------------------

        private static void BuildHeightmap(WorldGrid grid, TerrainSettings s, Noise land, Noise mountain, Noise detail)
        {
            int w = grid.Width, d = grid.Depth;
            float invW = 1f / w, invD = 1f / d;

            for (int z = 0; z <= d; z++)
            {
                for (int x = 0; x <= w; x++)
                {
                    float nx = x * invW;
                    float nz = z * invD;

                    // Warping the sample point is what turns a smooth blobby coast into one
                    // with headlands and inlets.
                    Vector2 warped = land.Warp(nx * 3.1f, nz * 3.1f, 0.55f, 1.7f);

                    float baseHeight = land.Fbm01(warped.x, warped.y, 5, 1.0f);
                    float ridge = mountain.Ridged(nx * 2.4f + 31.7f, nz * 2.4f - 12.3f, 4, 1.0f);

                    // Distance from the seaward edge, 0 at the shore-most edge, 1 far inland.
                    float inland = InlandFactor(nx, nz, s.OceanEdge);

                    // Push the seaward strip below sea level and lift the interior.
                    float shoreMask = Mathf.SmoothStep(0f, 1f, Mathf.InverseLerp(s.OceanShare * 0.55f, s.OceanShare + 0.30f, inland));
                    float height = Mathf.Lerp(-0.42f, 0.30f, shoreMask) + (baseHeight - 0.5f) * 0.55f;

                    // Mountains only inland, ramped in so they never crowd the coast.
                    float mountainMask = Mathf.SmoothStep(0f, 1f, Mathf.InverseLerp(0.45f, 0.95f, inland));
                    height += ridge * s.MountainAmount * 0.85f * mountainMask;

                    // Fine detail so nothing looks mathematically smooth up close.
                    height += detail.Fbm(nx * 14f, nz * 14f, 3, 1f) * 0.035f;

                    grid.SetCorner(x, z, height * s.HeightScale);
                }
            }
        }

        /// <summary>0 at the ocean edge of the map, rising to 1 at the far inland edge.</summary>
        private static float InlandFactor(float nx, float nz, int oceanEdge)
        {
            switch (oceanEdge & 3)
            {
                case 0: return 1f - nx;   // ocean on +X
                case 1: return 1f - nz;   // ocean on +Z
                case 2: return nx;        // ocean on -X
                default: return nz;       // ocean on -Z
            }
        }

        // ---- Water ----------------------------------------------------------------------

        /// <summary>
        /// Flood fill from the map border through everything below sea level. Only water that
        /// can reach the edge is ocean - the rest is a basin, and becomes a lake.
        /// </summary>
        private static void FloodFillOcean(WorldGrid grid)
        {
            int w = grid.Width, d = grid.Depth;
            var queue = new Queue<Coord>();
            var seen = new bool[w * d];

            for (int x = 0; x < w; x++)
            {
                TrySeedOcean(grid, seen, queue, new Coord(x, 0));
                TrySeedOcean(grid, seen, queue, new Coord(x, d - 1));
            }
            for (int z = 0; z < d; z++)
            {
                TrySeedOcean(grid, seen, queue, new Coord(0, z));
                TrySeedOcean(grid, seen, queue, new Coord(w - 1, z));
            }

            while (queue.Count > 0)
            {
                Coord c = queue.Dequeue();
                grid.At(c).Flags |= TileFlags.Water;
                grid.SetWaterLevel(c.X, c.Z, WorldGrid.SeaLevel);

                for (int i = 0; i < GridMath.Neighbors4.Length; i++)
                {
                    Coord n = c + GridMath.Neighbors4[i];
                    TrySeedOcean(grid, seen, queue, n);
                }
            }
        }

        private static void TrySeedOcean(WorldGrid grid, bool[] seen, Queue<Coord> queue, Coord c)
        {
            if (!grid.InBounds(c)) return;
            int idx = grid.Index(c.X, c.Z);
            if (seen[idx]) return;
            if (grid.At(c.X, c.Z).Height >= WorldGrid.SeaLevel) return;
            seen[idx] = true;
            queue.Enqueue(c);
        }

        /// <summary>
        /// Inland lakes. Two sources: basins already below sea level that the ocean fill did
        /// not reach, and noise-selected hollows in the highlands which get dug out and filled
        /// to their own surface level.
        /// </summary>
        private static void CarveLakes(WorldGrid grid, TerrainSettings s, Noise lakeNoise)
        {
            int w = grid.Width, d = grid.Depth;

            // Enclosed basins below sea level fill up to sea level.
            for (int z = 0; z < d; z++)
            {
                for (int x = 0; x < w; x++)
                {
                    ref Tile t = ref grid.At(x, z);
                    if (t.IsWater) continue;
                    if (t.Height < WorldGrid.SeaLevel)
                    {
                        t.Flags |= TileFlags.Water;
                        grid.SetWaterLevel(x, z, WorldGrid.SeaLevel);
                    }
                }
            }

            if (s.LakeAmount <= 0.01f) return;

            // Highland hollows: a broad noise field picks candidate regions, then anything
            // locally low inside one is dug to a shared surface.
            float threshold = Mathf.Lerp(0.80f, 0.56f, Mathf.Clamp01(s.LakeAmount));
            var visited = new bool[w * d];

            for (int z = 2; z < d - 2; z++)
            {
                for (int x = 2; x < w - 2; x++)
                {
                    int idx = grid.Index(x, z);
                    if (visited[idx]) continue;
                    if (grid.At(x, z).IsWater) continue;

                    float lakeField = lakeNoise.Fbm01(x * 0.035f, z * 0.035f, 3, 1f);
                    if (lakeField < threshold) continue;
                    if (grid.At(x, z).Height < WorldGrid.SeaLevel + 1.5f) continue;

                    FloodLakeBasin(grid, lakeNoise, visited, new Coord(x, z), threshold);
                }
            }
        }

        /// <summary>
        /// Grows one lake from a seed tile: collect connected tiles that are still inside the
        /// noise region, then set the surface a little above the lowest of them and sink the
        /// bed beneath it.
        /// </summary>
        private static void FloodLakeBasin(WorldGrid grid, Noise lakeNoise, bool[] visited, Coord seed, float threshold)
        {
            var open = new Queue<Coord>();
            var members = new List<Coord>();
            open.Enqueue(seed);
            visited[grid.Index(seed.X, seed.Z)] = true;

            float lowest = float.MaxValue;

            while (open.Count > 0 && members.Count < 2600)
            {
                Coord c = open.Dequeue();
                members.Add(c);
                lowest = Mathf.Min(lowest, grid.At(c.X, c.Z).Height);

                for (int i = 0; i < GridMath.Neighbors4.Length; i++)
                {
                    Coord n = c + GridMath.Neighbors4[i];
                    if (!grid.InBounds(n)) continue;
                    int ni = grid.Index(n.X, n.Z);
                    if (visited[ni]) continue;
                    if (grid.At(n.X, n.Z).IsWater) continue;

                    float field = lakeNoise.Fbm01(n.X * 0.035f, n.Z * 0.035f, 3, 1f);
                    if (field < threshold) continue;

                    visited[ni] = true;
                    open.Enqueue(n);
                }
            }

            // Too small to read as a lake - leave it as a damp hollow instead.
            if (members.Count < 18) return;

            float surface = lowest + 0.9f;

            for (int i = 0; i < members.Count; i++)
            {
                Coord c = members[i];
                ref Tile t = ref grid.At(c.X, c.Z);
                t.Flags |= TileFlags.Water;
                grid.SetWaterLevel(c.X, c.Z, surface);

                // Dig the bed so the lake has depth rather than being a decal on a hill.
                float target = surface - Mathf.Lerp(0.6f, 3.2f, Mathf.Clamp01((members.Count - 18) / 500f));
                LowerCornersTo(grid, c, target);
            }
        }

        private static void LowerCornersTo(WorldGrid grid, Coord c, float target)
        {
            for (int dz = 0; dz <= 1; dz++)
                for (int dx = 0; dx <= 1; dx++)
                {
                    float h = grid.GetCorner(c.X + dx, c.Z + dz);
                    if (h > target) grid.SetCorner(c.X + dx, c.Z + dz, target);
                }
        }

        // ---- Rivers ---------------------------------------------------------------------

        /// <summary>
        /// Rivers start high, walk downhill with a bit of momentum so they meander instead of
        /// zig-zagging, and widen as they go. They stop when they reach any existing water.
        /// Returns how many actually made it.
        /// </summary>
        private static int CarveRivers(WorldGrid grid, TerrainSettings s, Rng rng)
        {
            int carved = 0;
            int attempts = 0;
            int wanted = Mathf.Clamp(s.RiverCount, 0, 8);

            while (carved < wanted && attempts < wanted * 14)
            {
                attempts++;
                Coord source = FindRiverSource(grid, s, rng);
                if (!source.IsValid) continue;
                if (CarveOneRiver(grid, source, rng)) carved++;
            }
            return carved;
        }

        private static Coord FindRiverSource(WorldGrid grid, TerrainSettings s, Rng rng)
        {
            float best = float.MinValue;
            Coord bestCoord = Coord.Invalid;

            // Sample a handful of candidates and take the highest dry one.
            for (int i = 0; i < 40; i++)
            {
                int x = rng.Range(6, grid.Width - 6);
                int z = rng.Range(6, grid.Depth - 6);
                Tile t = grid.Get(x, z);
                if (t.IsWater) continue;
                if (t.Height < s.HeightScale * 0.30f) continue;

                float score = t.Height + rng.Range(0f, 2f);
                if (score > best)
                {
                    best = score;
                    bestCoord = new Coord(x, z);
                }
            }
            return bestCoord;
        }

        private static bool CarveOneRiver(WorldGrid grid, Coord source, Rng rng)
        {
            var path = new List<Coord>(256);
            Coord current = source;
            Vector2 momentum = Vector2.zero;
            bool reachedWater = false;

            for (int step = 0; step < 900; step++)
            {
                path.Add(current);

                if (grid.Get(current).IsWater && step > 2)
                {
                    reachedWater = true;
                    break;
                }

                // Steepest descent, nudged by the direction we were already travelling.
                Coord next = Coord.Invalid;
                float bestScore = float.MaxValue;
                float currentHeight = grid.Get(current).Height;

                for (int i = 0; i < GridMath.Neighbors8.Length; i++)
                {
                    Coord cand = current + GridMath.Neighbors8[i];
                    if (!grid.InBounds(cand)) continue;

                    float h = grid.Get(cand).Height;
                    Vector2 dir = new Vector2(GridMath.Neighbors8[i].X, GridMath.Neighbors8[i].Z).normalized;
                    float align = Vector2.Dot(dir, momentum);
                    float score = h - align * 0.55f + rng.Range(-0.12f, 0.12f);

                    if (score < bestScore)
                    {
                        bestScore = score;
                        next = cand;
                    }
                }

                if (!next.IsValid) break;

                // Stuck in a pit: flood it slightly and carry on rather than giving up.
                if (grid.Get(next).Height >= currentHeight + 0.35f)
                {
                    ref Tile pit = ref grid.At(current.X, current.Z);
                    pit.Flags |= TileFlags.Water;
                    grid.SetWaterLevel(current.X, current.Z, currentHeight + 0.4f);
                    break;
                }

                Vector2 moved = new Vector2(next.X - current.X, next.Z - current.Z).normalized;
                momentum = Vector2.Lerp(momentum, moved, 0.45f);
                current = next;
            }

            if (path.Count < 14) return false;

            // Carve the channel: wider and deeper the further downstream we are.
            for (int i = 0; i < path.Count; i++)
            {
                float t = i / (float)(path.Count - 1);
                float width = Mathf.Lerp(0.8f, 2.6f, t);
                float depth = Mathf.Lerp(0.5f, 2.1f, t);
                int r = Mathf.CeilToInt(width);

                Coord c = path[i];
                float surface = grid.Get(c).Height;

                for (int dz = -r; dz <= r; dz++)
                {
                    for (int dx = -r; dx <= r; dx++)
                    {
                        float dist = Mathf.Sqrt(dx * dx + dz * dz);
                        if (dist > width) continue;

                        Coord n = new Coord(c.X + dx, c.Z + dz);
                        if (!grid.InBounds(n)) continue;

                        float falloff = 1f - (dist / Mathf.Max(width, 0.001f));
                        float bed = surface - depth * falloff;

                        ref Tile tile = ref grid.At(n.X, n.Z);
                        if (!tile.IsWater)
                        {
                            tile.Flags |= TileFlags.Water | TileFlags.River;
                            grid.SetWaterLevel(n.X, n.Z, surface - depth * 0.25f);
                        }
                        else
                        {
                            tile.Flags |= TileFlags.River;
                        }
                        LowerCornersTo(grid, n, bed);
                    }
                }
            }

            return reachedWater || path.Count > 40;
        }

        // ---- Classification --------------------------------------------------------------

        private static void ClassifyTerrain(WorldGrid grid, TerrainSettings s, Noise forest, Noise detail)
        {
            float rockLine = s.HeightScale * RockHeight;
            float snowLine = s.HeightScale * SnowHeight;

            for (int z = 0; z < grid.Depth; z++)
            {
                for (int x = 0; x < grid.Width; x++)
                {
                    ref Tile t = ref grid.At(x, z);

                    if (t.IsWater)
                    {
                        float depth = grid.WaterDepthAt(x, z);
                        t.Terrain = depth > 2.2f ? TerrainType.DeepWater : TerrainType.ShallowWater;
                        t.TreeDensity = 0;
                        continue;
                    }

                    float h = t.Height;
                    float slope = grid.SlopeAt(x, z);

                    // Steep ground is unbuildable regardless of what it is made of.
                    if (slope > 2.4f) t.Flags |= TileFlags.Blocked;

                    if (h > snowLine)
                    {
                        t.Terrain = TerrainType.Snow;
                    }
                    else if (h > rockLine || slope > 2.0f)
                    {
                        t.Terrain = TerrainType.Rock;
                    }
                    else if (h < WorldGrid.SeaLevel + BeachBand && grid.IsWaterAdjacent(new Coord(x, z)))
                    {
                        t.Terrain = TerrainType.Beach;
                    }
                    else
                    {
                        float forestField = forest.Fbm01(x * 0.028f, z * 0.028f, 4, 1f);
                        float bias = Mathf.Lerp(0.72f, 0.42f, Mathf.Clamp01(s.ForestAmount));

                        if (forestField > bias && slope < 1.6f)
                        {
                            t.Terrain = TerrainType.Forest;
                            t.TreeDensity = (byte)Mathf.Clamp(
                                Mathf.RoundToInt((forestField - bias) / Mathf.Max(0.001f, 1f - bias) * 255f), 40, 255);
                        }
                        else
                        {
                            float meadowField = detail.Fbm01(x * 0.05f + 60f, z * 0.05f - 20f, 3, 1f);
                            t.Terrain = meadowField > 0.58f ? TerrainType.Meadow : TerrainType.Grass;
                            t.TreeDensity = (byte)(forestField > bias * 0.82f ? Mathf.RoundToInt(forestField * 60f) : 0);
                        }
                    }

                    // Riverbanks read differently and are the best farmland.
                    if ((t.Flags & TileFlags.River) == 0 && IsRiverAdjacent(grid, new Coord(x, z)) && t.Terrain != TerrainType.Rock)
                    {
                        t.Terrain = TerrainType.Riverbank;
                    }
                }
            }
        }

        private static bool IsRiverAdjacent(WorldGrid grid, Coord c)
        {
            for (int i = 0; i < GridMath.Neighbors8.Length; i++)
            {
                Coord n = c + GridMath.Neighbors8[i];
                if (grid.InBounds(n) && (grid.Get(n).Flags & TileFlags.River) != 0) return true;
            }
            return false;
        }

        /// <summary>
        /// Fertility combines fresh water nearby, flat ground and a little noise. It is what
        /// the farming system reads for yield, so the shape of this function is the shape of
        /// where the player will want to farm.
        /// </summary>
        private static void ComputeFertility(WorldGrid grid, TerrainSettings s, Noise detail)
        {
            int w = grid.Width, d = grid.Depth;

            // Chebyshev distance transform to the nearest fresh water, two sweeps.
            var dist = new int[w * d];
            const int Far = 9999;

            for (int i = 0; i < dist.Length; i++) dist[i] = Far;
            for (int z = 0; z < d; z++)
                for (int x = 0; x < w; x++)
                {
                    Tile t = grid.Get(x, z);
                    bool fresh = t.IsWater && (t.Flags & TileFlags.River) != 0;
                    // Lakes above sea level count as fresh too.
                    if (t.IsWater && grid.GetWaterLevel(x, z) > WorldGrid.SeaLevel + 0.5f) fresh = true;
                    if (fresh) dist[grid.Index(x, z)] = 0;
                }

            for (int z = 0; z < d; z++)
                for (int x = 0; x < w; x++)
                {
                    int i = grid.Index(x, z);
                    if (x > 0) dist[i] = Mathf.Min(dist[i], dist[i - 1] + 1);
                    if (z > 0) dist[i] = Mathf.Min(dist[i], dist[i - w] + 1);
                    if (x > 0 && z > 0) dist[i] = Mathf.Min(dist[i], dist[i - w - 1] + 1);
                }
            for (int z = d - 1; z >= 0; z--)
                for (int x = w - 1; x >= 0; x--)
                {
                    int i = grid.Index(x, z);
                    if (x < w - 1) dist[i] = Mathf.Min(dist[i], dist[i + 1] + 1);
                    if (z < d - 1) dist[i] = Mathf.Min(dist[i], dist[i + w] + 1);
                    if (x < w - 1 && z < d - 1) dist[i] = Mathf.Min(dist[i], dist[i + w + 1] + 1);
                }

            for (int z = 0; z < d; z++)
            {
                for (int x = 0; x < w; x++)
                {
                    ref Tile t = ref grid.At(x, z);
                    if (t.IsWater) { t.Fertility = 0; continue; }

                    float moisture = Mathf.Clamp01(1f - dist[grid.Index(x, z)] / 34f);
                    float flatness = Mathf.Clamp01(1f - grid.SlopeAt(x, z) / 1.8f);
                    float altitudePenalty = Mathf.Clamp01(1f - Mathf.Max(0f, t.Height - s.HeightScale * 0.42f) / (s.HeightScale * 0.4f));
                    float grain = detail.Fbm01(x * 0.06f - 11f, z * 0.06f + 33f, 3, 1f);

                    float fertility =
                        moisture * 0.42f +
                        flatness * 0.26f +
                        altitudePenalty * 0.16f +
                        grain * 0.16f;

                    if (t.Terrain == TerrainType.Riverbank) fertility += 0.18f;
                    if (t.Terrain == TerrainType.Meadow) fertility += 0.10f;
                    if (t.Terrain == TerrainType.Beach) fertility -= 0.30f;
                    if (t.Terrain == TerrainType.Rock || t.Terrain == TerrainType.Snow) fertility -= 0.55f;

                    t.Fertility = (byte)Mathf.Clamp(Mathf.RoundToInt(fertility * 255f), 0, 255);
                }
            }
        }

        private static void MarkCoast(WorldGrid grid)
        {
            for (int z = 0; z < grid.Depth; z++)
                for (int x = 0; x < grid.Width; x++)
                {
                    ref Tile t = ref grid.At(x, z);
                    if (t.IsWater) continue;
                    if (grid.IsWaterAdjacent(new Coord(x, z))) t.Flags |= TileFlags.Coast;
                }
        }

        private static float WaterShare(WorldGrid grid)
        {
            int count = 0;
            Tile[] tiles = grid.RawTiles;
            for (int i = 0; i < tiles.Length; i++) if (tiles[i].IsWater) count++;
            return tiles.Length > 0 ? count / (float)tiles.Length : 0f;
        }

        /// <summary>
        /// Picks a sensible starting spot: flat, fertile, dry, near fresh water and not in a
        /// corner. The camera opens here and the first road is suggested from it.
        /// </summary>
        public static Coord FindStartingSite(WorldGrid grid)
        {
            Coord best = new Coord(grid.Width / 2, grid.Depth / 2);
            float bestScore = float.MinValue;
            int margin = 12;

            for (int z = margin; z < grid.Depth - margin; z += 2)
            {
                for (int x = margin; x < grid.Width - margin; x += 2)
                {
                    Tile t = grid.Get(x, z);
                    if (t.IsWater || (t.Flags & TileFlags.Blocked) != 0) continue;

                    float flat = 1f - Mathf.Clamp01(grid.MaxSlopeInFootprint(new Coord(x, z), 6, 6) / 3f);
                    if (flat < 0.35f) continue;

                    float fertility = t.Fertility / 255f;
                    float centreBias = 1f - Vector2.Distance(
                        new Vector2(x / (float)grid.Width, z / (float)grid.Depth),
                        new Vector2(0.5f, 0.5f)) * 1.4f;

                    float waterBonus = 0f;
                    foreach (Coord n in GridMath.Disc(new Coord(x, z), 10f))
                        if (grid.InBounds(n) && grid.Get(n).IsWater) { waterBonus = 1f; break; }

                    float score = flat * 2.0f + fertility * 1.4f + centreBias * 1.1f + waterBonus * 0.8f;
                    if (score > bestScore)
                    {
                        bestScore = score;
                        best = new Coord(x, z);
                    }
                }
            }
            return best;
        }
    }
}
