using System.Collections.Generic;
using UnityEngine;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Buildings
{
    /// <summary>
    /// One placed building. The construction fields are what let a building rise out of the
    /// ground over several in-game days instead of popping into existence.
    /// </summary>
    public sealed class BuildingInstance
    {
        public int Id;
        public BuildingDef Def;
        public Coord Origin;
        public int Rotation;              // 0-3, quarter turns
        public int Seed;

        public GameObject Root;
        public Transform Model;
        public Transform Animated;        // windmill sails, radar dishes, treatment scrapers

        /// <summary>0 while under construction, 1 once finished.</summary>
        public float BuildProgress;
        public bool IsComplete { get { return BuildProgress >= 1f; } }

        /// <summary>Staff actually working here, which can be below Def.Jobs if nobody applied.</summary>
        public int StaffedJobs;
        public int Occupants;

        public bool HasPower;
        public bool HasWater;
        public bool HasSewage;
        public bool HasRoadAccess;

        /// <summary>0-1. Falls without services, drives abandonment when it hits zero.</summary>
        public float Condition = 1f;

        /// <summary>Set while a fire is burning here.</summary>
        public bool OnFire;
        public float FireIntensity;

        public float FoodStored;
        public float AgeDays;

        public Coord FrontDoor;           // adjacent road tile, or Invalid

        /// <summary>Centre of the footprint in world space.</summary>
        public Vector3 WorldCenter;

        public int SizeX { get { return (Rotation % 2 == 0) ? Def.SizeX : Def.SizeZ; } }
        public int SizeZ { get { return (Rotation % 2 == 0) ? Def.SizeZ : Def.SizeX; } }
    }

    /// <summary>
    /// Owns every placed building: validation, placement, the mesh, construction progress and
    /// demolition. Keeping all of that in one place means the tile grid and the visible world
    /// can never disagree about what is standing where.
    /// </summary>
    public sealed class BuildingRegistry : MonoBehaviour
    {
        private readonly List<BuildingInstance> _buildings = new List<BuildingInstance>();
        private readonly Queue<int> _freeIds = new Queue<int>();
        private readonly Dictionary<string, Mesh> _meshCache = new Dictionary<string, Mesh>();

        private WorldGrid _grid;
        private RoadNetwork _roads;
        private TerrainRenderer _terrain;
        private Transform _container;

        /// <summary>Raised whenever the standing stock changes, so the simulation can re-index.</summary>
        public event System.Action BuildingsChanged;

        public IReadOnlyList<BuildingInstance> Buildings { get { return _buildings; } }

        public void Initialise(WorldGrid grid, RoadNetwork roads, TerrainRenderer terrain)
        {
            _grid = grid;
            _roads = roads;
            _terrain = terrain;

            var go = new GameObject("Buildings");
            go.transform.SetParent(transform, false);
            _container = go.transform;
        }

        public BuildingInstance GetById(int id)
        {
            if (id < 0 || id >= _buildings.Count) return null;
            return _buildings[id];
        }

        public BuildingInstance GetAt(Coord c)
        {
            if (!_grid.InBounds(c)) return null;
            return GetById(_grid.Get(c).BuildingId);
        }

        // ---- Validation ------------------------------------------------------------------

        public enum PlacementResult
        {
            Ok = 0,
            OutOfBounds,
            Occupied,
            OnWater,
            NotOnWater,
            TooSteep,
            NoRoadAccess,
            NoWaterAdjacency,
            Locked,
            TooExpensive
        }

        /// <summary>
        /// Checks a candidate placement. Returning a reason rather than a bool is what lets the
        /// UI tell the player *why* the ghost is red.
        /// </summary>
        public PlacementResult Validate(BuildingDef def, Coord origin, int rotation, int playerLevel, int funds)
        {
            if (def == null) return PlacementResult.OutOfBounds;
            if (def.RequiredLevel > playerLevel) return PlacementResult.Locked;
            if (def.Cost > funds) return PlacementResult.TooExpensive;

            int sx = (rotation % 2 == 0) ? def.SizeX : def.SizeZ;
            int sz = (rotation % 2 == 0) ? def.SizeZ : def.SizeX;

            if (!_grid.InBounds(origin, sx, sz)) return PlacementResult.OutOfBounds;

            bool anyWater = false;
            bool allWater = true;

            foreach (Coord c in GridMath.Footprint(origin, sx, sz))
            {
                Tile t = _grid.Get(c);
                if (t.BuildingId >= 0) return PlacementResult.Occupied;
                if (_roads.HasRoad(c)) return PlacementResult.Occupied;
                if (t.IsWater) anyWater = true; else allWater = false;
                if ((t.Flags & TileFlags.Blocked) != 0 && !def.PlaceOnWater) return PlacementResult.TooSteep;
            }

            if (anyWater && !def.PlaceOnWater) return PlacementResult.OnWater;
            if (def.PlaceOnWater && !anyWater) return PlacementResult.NotOnWater;

            if (def.RequiresFlat && !allWater)
            {
                float slope = _grid.MaxSlopeInFootprint(origin, sx, sz);
                if (slope > def.MaxSlope) return PlacementResult.TooSteep;
            }

            if (def.RequiresWaterAdjacency && !anyWater)
            {
                bool nearWater = false;
                foreach (Coord c in GridMath.Footprint(origin, sx, sz))
                {
                    if (_grid.IsWaterAdjacent(c)) { nearWater = true; break; }
                }
                if (!nearWater) return PlacementResult.NoWaterAdjacency;
            }

            if (def.RequiresRoad)
            {
                Coord road;
                if (!TryFindFrontage(origin, sx, sz, out road)) return PlacementResult.NoRoadAccess;
            }

            return PlacementResult.Ok;
        }

        /// <summary>Finds an adjacent road that buildings may front onto (so, not a highway).</summary>
        private bool TryFindFrontage(Coord origin, int sx, int sz, out Coord road)
        {
            for (int x = origin.X - 1; x <= origin.X + sx; x++)
            {
                if (Frontage(new Coord(x, origin.Z - 1), out road)) return true;
                if (Frontage(new Coord(x, origin.Z + sz), out road)) return true;
            }
            for (int z = origin.Z - 1; z <= origin.Z + sz; z++)
            {
                if (Frontage(new Coord(origin.X - 1, z), out road)) return true;
                if (Frontage(new Coord(origin.X + sx, z), out road)) return true;
            }
            road = Coord.Invalid;
            return false;
        }

        private bool Frontage(Coord c, out Coord road)
        {
            if (_grid.InBounds(c) && _roads.AllowsFrontage(c))
            {
                road = c;
                return true;
            }
            road = Coord.Invalid;
            return false;
        }

        public static string DescribeResult(PlacementResult result)
        {
            switch (result)
            {
                case PlacementResult.Ok: return "Ready to build";
                case PlacementResult.OutOfBounds: return "Outside the map";
                case PlacementResult.Occupied: return "Something is already here";
                case PlacementResult.OnWater: return "Cannot build on water";
                case PlacementResult.NotOnWater: return "Must be built on water";
                case PlacementResult.TooSteep: return "Ground is too steep";
                case PlacementResult.NoRoadAccess: return "Needs a road alongside";
                case PlacementResult.NoWaterAdjacency: return "Must be beside water";
                case PlacementResult.Locked: return "Not unlocked yet";
                case PlacementResult.TooExpensive: return "Cannot afford it";
                default: return "Cannot build here";
            }
        }

        // ---- Placement --------------------------------------------------------------------

        /// <summary>
        /// Creates the building. Assumes <see cref="Validate"/> already passed - the caller is
        /// responsible for charging the player and awarding XP.
        /// </summary>
        public BuildingInstance Place(BuildingDef def, Coord origin, int rotation, int seed, bool instant = false, bool levelGround = true)
        {
            int sx = (rotation % 2 == 0) ? def.SizeX : def.SizeZ;
            int sz = (rotation % 2 == 0) ? def.SizeZ : def.SizeX;

            var b = new BuildingInstance
            {
                Def = def,
                Origin = origin,
                Rotation = rotation & 3,
                Seed = seed,
                BuildProgress = instant ? 1f : 0f
            };

            // Flatten the ground first so nothing floats or buries itself in a slope. Skipped
            // when restoring a save: the heightmap already holds the levelled ground, and
            // flattening it again would nudge it further every time the game was loaded.
            float groundY;
            if (def.PlaceOnWater)
                groundY = _grid.GetWaterLevel(origin.X, origin.Z);
            else if (levelGround)
                groundY = _grid.LevelFootprint(origin, sx, sz);
            else
                groundY = AverageCornerHeight(origin, sx, sz);

            int id;
            if (_freeIds.Count > 0)
            {
                id = _freeIds.Dequeue();
                _buildings[id] = b;
            }
            else
            {
                id = _buildings.Count;
                _buildings.Add(b);
            }
            b.Id = id;

            foreach (Coord c in GridMath.Footprint(origin, sx, sz))
            {
                ref Tile t = ref _grid.At(c.X, c.Z);
                t.BuildingId = id;
                t.Flags |= TileFlags.Occupied;
            }

            Coord door;
            b.HasRoadAccess = TryFindFrontage(origin, sx, sz, out door);
            b.FrontDoor = door;

            b.WorldCenter = new Vector3(origin.X + sx * 0.5f, groundY, origin.Z + sz * 0.5f);
            BuildVisual(b);

            _terrain.MarkAreaDirty(origin, sx, sz);
            if (BuildingsChanged != null) BuildingsChanged();
            return b;
        }

        private void BuildVisual(BuildingInstance b)
        {
            var root = new GameObject(b.Def.DisplayName + " #" + b.Id);
            root.transform.SetParent(_container, false);
            root.transform.position = b.WorldCenter;
            root.transform.rotation = Quaternion.Euler(0f, b.Rotation * 90f, 0f);
            b.Root = root;

            var modelGo = new GameObject("Model");
            modelGo.transform.SetParent(root.transform, false);
            b.Model = modelGo.transform;

            var filter = modelGo.AddComponent<MeshFilter>();
            var renderer = modelGo.AddComponent<MeshRenderer>();
            filter.sharedMesh = GetMesh(b.Def, b.Seed);
            renderer.sharedMaterial = MaterialLibrary.Emissive;

            // A box collider is enough for picking - a mesh collider per building would be
            // thousands of colliders for no gain.
            var collider = root.AddComponent<BoxCollider>();
            collider.size = new Vector3(b.Def.SizeX * 0.9f, 2f, b.Def.SizeZ * 0.9f);
            collider.center = new Vector3(0f, 1f, 0f);

            AttachMovingParts(b);
            ApplyConstructionVisual(b);
        }

        /// <summary>Caches one mesh per (definition, seed) pair so repeats are free.</summary>
        private Mesh GetMesh(BuildingDef def, int seed)
        {
            // Variants are capped so a city of 500 houses holds a handful of meshes, not 500.
            int variant = Mathf.Abs(seed) % 6;
            string key = def.Id + "#" + variant;

            Mesh mesh;
            if (_meshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = BuildingMeshFactory.Build(def, variant * 7919 + def.Id.GetHashCode());
            _meshCache[key] = mesh;
            return mesh;
        }

        /// <summary>
        /// Adds the child transform that a small animator script spins: windmill sails, the
        /// radar on a control tower, the scraper arms on a treatment works.
        /// </summary>
        private void AttachMovingParts(BuildingInstance b)
        {
            switch (b.Def.Archetype)
            {
                case BuildingArchetype.Windmill:
                {
                    var sails = new GameObject("Sails");
                    sails.transform.SetParent(b.Root.transform, false);
                    sails.transform.localPosition = new Vector3(0f, 2.55f, Mathf.Min(b.Def.SizeX, b.Def.SizeZ) * 0.33f * 0.8f + 0.12f);
                    b.Animated = sails.transform;

                    var mf = sails.AddComponent<MeshFilter>();
                    var mr = sails.AddComponent<MeshRenderer>();
                    mf.sharedMesh = WindmillSailMesh();
                    mr.sharedMaterial = MaterialLibrary.Opaque;

                    var spin = sails.AddComponent<SpinningPart>();
                    spin.Axis = Vector3.forward;
                    spin.DegreesPerSecond = 26f;
                    spin.WindDriven = true;
                    break;
                }
                case BuildingArchetype.WindTurbine:
                {
                    var rotor = new GameObject("Rotor");
                    rotor.transform.SetParent(b.Root.transform, false);
                    rotor.transform.localPosition = new Vector3(0f, 4.9f, 0.24f);
                    b.Animated = rotor.transform;

                    var mf = rotor.AddComponent<MeshFilter>();
                    var mr = rotor.AddComponent<MeshRenderer>();
                    mf.sharedMesh = TurbineRotorMesh();
                    mr.sharedMaterial = MaterialLibrary.Opaque;

                    var spin = rotor.AddComponent<SpinningPart>();
                    spin.Axis = Vector3.forward;
                    spin.DegreesPerSecond = 70f;
                    spin.WindDriven = true;
                    break;
                }
                case BuildingArchetype.ControlTower:
                {
                    var radar = new GameObject("Radar");
                    radar.transform.SetParent(b.Root.transform, false);
                    radar.transform.localPosition = new Vector3(0f, 5.5f, 0f);
                    b.Animated = radar.transform;

                    var spin = radar.AddComponent<SpinningPart>();
                    spin.Axis = Vector3.up;
                    spin.DegreesPerSecond = 40f;
                    break;
                }
            }
        }

        private static Mesh _sailMesh;
        private static Mesh WindmillSailMesh()
        {
            if (_sailMesh != null) return _sailMesh;
            var mb = new MeshBuilder();
            for (int i = 0; i < 4; i++)
            {
                mb.PushMatrix();
                mb.RotateZ(i * 90f + 18f);
                mb.Translate(0f, 1.15f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(0.1f, 2.1f, 0.035f), Palette.Timber);
                mb.AddBox(new Vector3(0.16f, 0f, 0.01f), new Vector3(0.22f, 1.9f, 0.012f), Palette.Plaster);
                mb.PopMatrix();
            }
            mb.AddCylinder(new Vector3(0f, 0f, -0.08f), 0.09f, 0.09f, 0.16f, 6, Palette.Timber, true);
            _sailMesh = mb.ToMesh("WindmillSails");
            return _sailMesh;
        }

        private static Mesh _rotorMesh;
        private static Mesh TurbineRotorMesh()
        {
            if (_rotorMesh != null) return _rotorMesh;
            var mb = new MeshBuilder();
            Color white = Palette.Hex("EEF2F6");
            for (int i = 0; i < 3; i++)
            {
                mb.PushMatrix();
                mb.RotateZ(i * 120f);
                mb.Translate(0f, 1.5f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(0.13f, 2.9f, 0.03f), white, Palette.Shade(white, 0.1f));
                mb.PopMatrix();
            }
            mb.AddCylinder(new Vector3(0f, 0f, -0.05f), 0.09f, 0.06f, 0.1f, 6, white, true);
            _rotorMesh = mb.ToMesh("TurbineRotor");
            return _rotorMesh;
        }

        // ---- Construction --------------------------------------------------------------------

        /// <summary>
        /// A building under construction is squashed down and tinted towards scaffolding, so the
        /// player can see the city physically growing.
        /// </summary>
        public void ApplyConstructionVisual(BuildingInstance b)
        {
            if (b.Model == null) return;

            if (b.IsComplete)
            {
                b.Model.localScale = Vector3.one;
                b.Model.localPosition = Vector3.zero;
                return;
            }

            float t = Mathf.Clamp01(b.BuildProgress);
            // Rise out of the ground rather than scaling from nothing, which reads better.
            float shown = Mathf.Lerp(0.12f, 1f, Easing.OutCubic(t));
            b.Model.localScale = new Vector3(1f, shown, 1f);
        }

        /// <summary>Advances construction. Returns true on the tick it completes.</summary>
        public bool AdvanceConstruction(BuildingInstance b, float days)
        {
            if (b.IsComplete) return false;

            // Bigger buildings take longer; a cottage is up in a couple of days, a nuclear
            // plant takes most of a season.
            float totalDays = 1.2f + b.Def.FootprintArea * 0.35f + b.Def.Cost * 0.0025f;
            b.BuildProgress = Mathf.Clamp01(b.BuildProgress + days / totalDays);
            ApplyConstructionVisual(b);

            return b.IsComplete;
        }

        // ---- Demolition -----------------------------------------------------------------------

        /// <summary>Removes a building and frees its tiles. Returns the refund due.</summary>
        public int Demolish(BuildingInstance b, float refundFraction = 0.25f)
        {
            if (b == null) return 0;

            int sx = b.SizeX, sz = b.SizeZ;
            foreach (Coord c in GridMath.Footprint(b.Origin, sx, sz))
            {
                if (!_grid.InBounds(c)) continue;
                ref Tile t = ref _grid.At(c.X, c.Z);
                if (t.BuildingId == b.Id)
                {
                    t.BuildingId = -1;
                    t.Flags &= ~TileFlags.Occupied;
                }
            }

            if (b.Root != null) Destroy(b.Root);
            _buildings[b.Id] = null;
            _freeIds.Enqueue(b.Id);

            _terrain.MarkAreaDirty(b.Origin, sx, sz);
            if (BuildingsChanged != null) BuildingsChanged();

            // Only part-built things refund proportionally - finished ones refund the flat rate.
            float fraction = b.IsComplete ? refundFraction : refundFraction + (1f - b.BuildProgress) * 0.4f;
            return Mathf.RoundToInt(b.Def.Cost * Mathf.Clamp01(fraction));
        }

        /// <summary>Mean corner height under a footprint, without altering it.</summary>
        private float AverageCornerHeight(Coord origin, int sizeX, int sizeZ)
        {
            float sum = 0f;
            int count = 0;
            for (int z = origin.Z; z <= origin.Z + sizeZ; z++)
            {
                for (int x = origin.X; x <= origin.X + sizeX; x++)
                {
                    sum += _grid.GetCorner(x, z);
                    count++;
                }
            }
            return count > 0 ? sum / count : 0f;
        }

        /// <summary>
        /// Removes every building and frees its tiles, refunding nothing. Used when a save is
        /// loaded into a game that is already running.
        /// </summary>
        public void ClearAll()
        {
            for (int i = 0; i < _buildings.Count; i++)
            {
                BuildingInstance b = _buildings[i];
                if (b == null) continue;

                foreach (Coord c in GridMath.Footprint(b.Origin, b.SizeX, b.SizeZ))
                {
                    if (!_grid.InBounds(c)) continue;
                    ref Tile t = ref _grid.At(c.X, c.Z);
                    if (t.BuildingId == b.Id)
                    {
                        t.BuildingId = -1;
                        t.Flags &= ~TileFlags.Occupied;
                    }
                }

                if (b.Root != null) Destroy(b.Root);
            }

            _buildings.Clear();
            _freeIds.Clear();

            _terrain.MarkAllDirty();
            if (BuildingsChanged != null) BuildingsChanged();
        }

        /// <summary>Total of a stat across every completed building - used all over the simulation.</summary>
        public float SumCompleted(System.Func<BuildingInstance, float> selector)
        {
            float total = 0f;
            for (int i = 0; i < _buildings.Count; i++)
            {
                BuildingInstance b = _buildings[i];
                if (b == null || !b.IsComplete) continue;
                total += selector(b);
            }
            return total;
        }

        public int CountOf(string defId)
        {
            int count = 0;
            for (int i = 0; i < _buildings.Count; i++)
            {
                BuildingInstance b = _buildings[i];
                if (b != null && b.Def.Id == defId) count++;
            }
            return count;
        }
    }

    /// <summary>
    /// Rotates a child transform. Wind-driven parts speed up in a gale and stop in still air,
    /// which ties the weather system to something the player can actually see.
    /// </summary>
    public sealed class SpinningPart : MonoBehaviour
    {
        public Vector3 Axis = Vector3.up;
        public float DegreesPerSecond = 30f;
        public bool WindDriven;

        /// <summary>Set each frame by the weather system. 0 = still, 1 = storm.</summary>
        public static float WindStrength = 0.4f;

        private void Update()
        {
            float speed = DegreesPerSecond;
            if (WindDriven) speed *= Mathf.Lerp(0.05f, 2.4f, WindStrength);
            transform.Rotate(Axis, speed * Time.deltaTime, Space.Self);
        }
    }
}
