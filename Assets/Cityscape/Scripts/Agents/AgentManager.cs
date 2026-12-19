using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Meshes;
using Cityscape.Simulation;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Agents
{
    /// <summary>
    /// Spawns and retires everything that moves.
    ///
    /// The population system knows there are 4,000 residents; this does not try to render 4,000
    /// people. It keeps a budgeted sample alive - a few hundred at most - weighted towards
    /// wherever the camera is, which is the only place the player can tell. The rest of the city
    /// is implied, and the overlays and numbers carry the truth.
    /// </summary>
    public sealed class AgentManager : MonoBehaviour
    {
        private WorldGrid _grid;
        private RoadNetwork _roads;
        private BuildingRegistry _buildings;
        private Pathfinder _finder;
        private IncidentSystem _incidents;
        private Camera _camera;
        private Rng _rng;

        private Transform _citizenRoot;
        private Transform _vehicleRoot;
        private Transform _aircraftRoot;
        private Transform _boatRoot;

        private readonly List<CitizenAgent> _citizens = new List<CitizenAgent>();
        private readonly List<VehicleAgent> _vehicles = new List<VehicleAgent>();
        private readonly List<AircraftAgent> _aircraft = new List<AircraftAgent>();
        private readonly List<BoatAgent> _boats = new List<BoatAgent>();

        private readonly Dictionary<string, Mesh> _meshCache = new Dictionary<string, Mesh>();

        // ---- Budgets. Tuned so a large city still renders comfortably. ---------------
        public int MaxCitizens = 220;
        public int MaxVehicles = 150;
        public int MaxAircraft = 6;
        public int MaxBoats = 10;

        /// <summary>Scales all four budgets, exposed as a graphics quality setting.</summary>
        public float DensityScale = 1f;

        private readonly List<BuildingInstance> _homes = new List<BuildingInstance>();
        private readonly List<BuildingInstance> _workplaces = new List<BuildingInstance>();
        private readonly List<BuildingInstance> _shops = new List<BuildingInstance>();
        private readonly List<BuildingInstance> _farms = new List<BuildingInstance>();
        private readonly List<BuildingInstance> _airports = new List<BuildingInstance>();
        private readonly List<BuildingInstance> _docks = new List<BuildingInstance>();
        private float _indexTimer;

        public int CitizenCount { get { return _citizens.Count; } }
        public int VehicleCount { get { return _vehicles.Count; } }

        public void Initialise(WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings,
                               Pathfinder finder, IncidentSystem incidents, Camera camera, int seed)
        {
            _grid = grid;
            _roads = roads;
            _buildings = buildings;
            _finder = finder;
            _incidents = incidents;
            _camera = camera;
            _rng = new Rng(seed + 7703);

            _citizenRoot = NewRoot("Citizens");
            _vehicleRoot = NewRoot("Vehicles");
            _aircraftRoot = NewRoot("Aircraft");
            _boatRoot = NewRoot("Boats");

            _buildings.BuildingsChanged += () => _indexTimer = 0f;
        }

        private Transform NewRoot(string name)
        {
            var go = new GameObject(name);
            go.transform.SetParent(transform, false);
            return go.transform;
        }

        private void Update()
        {
            float dt = Time.deltaTime;

            _indexTimer -= dt;
            if (_indexTimer <= 0f)
            {
                RebuildIndices();
                _indexTimer = 3f;
            }

            MaintainPopulations();
            _roads.DecayTraffic(dt);
        }

        /// <summary>Caches which buildings can act as homes, jobs, farms and so on.</summary>
        private void RebuildIndices()
        {
            _homes.Clear(); _workplaces.Clear(); _shops.Clear();
            _farms.Clear(); _airports.Clear(); _docks.Clear();

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete || !b.HasRoadAccess) continue;

                if (b.Occupants > 0) _homes.Add(b);
                if (b.StaffedJobs > 0) _workplaces.Add(b);

                if (b.Def.GrowsIn == ZoneType.CommercialLow || b.Def.GrowsIn == ZoneType.CommercialHigh
                    || b.Def.Id == "market") _shops.Add(b);

                if (b.Def.Category == BuildCategory.Farming) _farms.Add(b);
                if (b.Def.Id == "airport_terminal" || b.Def.Id == "runway" || b.Def.Id == "hangar") _airports.Add(b);
                if (b.Def.Id == "dock") _docks.Add(b);
            }
        }

        /// <summary>Tops up or trims each kind of agent towards what the city should support.</summary>
        private void MaintainPopulations()
        {
            int citizenTarget = Mathf.Min(
                Mathf.RoundToInt(MaxCitizens * DensityScale),
                _homes.Count * 2);

            int vehicleTarget = Mathf.Min(
                Mathf.RoundToInt(MaxVehicles * DensityScale),
                Mathf.RoundToInt(_roads.TileCount * 0.08f));

            int aircraftTarget = _airports.Count > 0 ? Mathf.Min(MaxAircraft, 1 + _airports.Count / 2) : 0;
            int boatTarget = _docks.Count > 0 || HasOpenWater() ? Mathf.Min(MaxBoats, 2 + _docks.Count * 2) : 0;

            // Spawn a few per frame at most, so a fast-growing city does not hitch.
            if (_citizens.Count < citizenTarget) SpawnCitizen();
            if (_vehicles.Count < vehicleTarget) SpawnVehicle();
            if (_aircraft.Count < aircraftTarget) SpawnAircraft();
            if (_boats.Count < boatTarget) SpawnBoat();

            if (_citizens.Count > citizenTarget + 10) RetireCitizen();
            if (_vehicles.Count > vehicleTarget + 10) RetireVehicle();
        }

        private bool HasOpenWater()
        {
            // A cheap check so coastal maps get boats even before the player builds a dock.
            Tile[] tiles = _grid.RawTiles;
            int sampled = 0;
            for (int i = 0; i < tiles.Length; i += 419)
            {
                if (tiles[i].IsWater) sampled++;
                if (sampled > 20) return true;
            }
            return false;
        }

        // ---- Citizens ----------------------------------------------------------------

        private void SpawnCitizen()
        {
            if (_homes.Count == 0) return;

            BuildingInstance home = _homes[_rng.Range(0, _homes.Count)];
            Coord start;
            if (!_finder.TryFindNearestRoad(home.FrontDoor.IsValid ? home.FrontDoor : home.Origin, true, 4, out start))
                return;

            CitizenRole role = PickRole();
            int seed = _rng.Range(0, 1000000);

            var go = new GameObject("Citizen");
            go.transform.SetParent(_citizenRoot, false);
            go.transform.position = GridMath.TileCenter(start, _roads.SurfaceY(start));

            var modelGo = new GameObject("Model");
            modelGo.transform.SetParent(go.transform, false);
            var mf = modelGo.AddComponent<MeshFilter>();
            var mr = modelGo.AddComponent<MeshRenderer>();
            mf.sharedMesh = CitizenMesh(role, seed);
            mr.sharedMaterial = MaterialLibrary.Opaque;
            mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;

            var agent = go.AddComponent<CitizenAgent>();
            agent.Bind(this, _grid, _roads, _finder);
            agent.Setup(modelGo.transform, role, seed);
            agent.Home = home;
            agent.Work = _workplaces.Count > 0 ? _workplaces[_rng.Range(0, _workplaces.Count)] : null;

            _citizens.Add(agent);
            RequestCitizenJourney(agent);
        }

        private CitizenRole PickRole()
        {
            float roll = _rng.NextFloat();
            if (roll < 0.12f) return CitizenRole.Child;
            if (roll < 0.22f) return CitizenRole.Student;
            if (roll < 0.34f) return CitizenRole.Worker;
            if (roll < 0.42f) return CitizenRole.Farmer;
            if (roll < 0.48f) return CitizenRole.Shopper;
            return CitizenRole.Resident;
        }

        private Mesh CitizenMesh(CitizenRole role, int seed)
        {
            // Six variants per role is plenty of visual variety and keeps the cache small.
            int variant = Mathf.Abs(seed) % 6;
            string key = "citizen_" + role + "_" + variant;

            Mesh mesh;
            if (_meshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = CitizenMeshFactory.BuildCitizen(role, variant * 13 + (int)role * 1009);
            _meshCache[key] = mesh;
            return mesh;
        }

        /// <summary>
        /// Gives a citizen somewhere to go. The schedule is loose on purpose - a street where
        /// everybody leaves at exactly 8am looks mechanical.
        /// </summary>
        public void RequestCitizenJourney(CitizenAgent agent)
        {
            if (agent == null) return;

            BuildingInstance from = agent.State == CitizenAgent.Activity.AtWork ? agent.Work : agent.Home;
            BuildingInstance to;

            float roll = _rng.NextFloat();
            if (agent.State == CitizenAgent.Activity.AtWork)
            {
                to = agent.Home;
                agent.State = CitizenAgent.Activity.TravellingHome;
            }
            else if (agent.Work != null && roll < 0.55f)
            {
                to = agent.Work;
                agent.State = CitizenAgent.Activity.TravellingToWork;
            }
            else if (_shops.Count > 0 && roll < 0.8f)
            {
                to = _shops[_rng.Range(0, _shops.Count)];
                agent.State = CitizenAgent.Activity.Shopping;
            }
            else
            {
                to = _homes.Count > 0 ? _homes[_rng.Range(0, _homes.Count)] : agent.Home;
                agent.State = CitizenAgent.Activity.Wandering;
            }

            if (from == null || to == null || from == to)
            {
                agent.Hide(false);
                return;
            }

            Coord start, end;
            if (!_finder.TryFindNearestRoad(from.FrontDoor.IsValid ? from.FrontDoor : from.Origin, true, 4, out start)) return;
            if (!_finder.TryFindNearestRoad(to.FrontDoor.IsValid ? to.FrontDoor : to.Origin, true, 4, out end)) return;

            // Snap to the start in case the building they were in has been demolished.
            if (Vector3.Distance(agent.transform.position, GridMath.TileCenter(start)) > 30f)
                agent.transform.position = GridMath.TileCenter(start, _roads.SurfaceY(start));

            if (agent.SetDestination(start, end)) agent.Hide(false);
        }

        private void RetireCitizen()
        {
            if (_citizens.Count == 0) return;
            int index = _rng.Range(0, _citizens.Count);
            CitizenAgent agent = _citizens[index];
            _citizens.RemoveAt(index);
            if (agent != null) Destroy(agent.gameObject);
        }

        // ---- Vehicles ------------------------------------------------------------------

        private void SpawnVehicle()
        {
            if (_roads.TileCount < 4) return;

            Coord start = RandomDrivableTile();
            if (!start.IsValid) return;

            VehicleKind kind = PickVehicleKind();
            VehicleAgent.Purpose purpose = PurposeFor(kind);
            int seed = _rng.Range(0, 1000000);

            var go = new GameObject("Vehicle");
            go.transform.SetParent(_vehicleRoot, false);
            go.transform.position = GridMath.TileCenter(start, _roads.SurfaceY(start));

            var bodyGo = new GameObject("Body");
            bodyGo.transform.SetParent(go.transform, false);
            var mf = bodyGo.AddComponent<MeshFilter>();
            var mr = bodyGo.AddComponent<MeshRenderer>();
            mf.sharedMesh = VehicleMesh(kind, seed);
            mr.sharedMaterial = MaterialLibrary.Emissive;
            mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;

            var agent = go.AddComponent<VehicleAgent>();
            agent.Bind(this, _grid, _roads, _finder);
            agent.Setup(bodyGo.transform, kind, purpose, seed);

            _vehicles.Add(agent);
            RequestVehicleJourney(agent);
        }

        private VehicleKind PickVehicleKind()
        {
            float roll = _rng.NextFloat();
            bool hasFarms = _farms.Count > 0;

            if (hasFarms && roll < 0.1f) return _rng.Chance(0.3f) ? VehicleKind.Harvester : VehicleKind.Tractor;
            if (roll < 0.16f) return VehicleKind.Van;
            if (roll < 0.22f) return VehicleKind.Truck;
            if (roll < 0.27f) return VehicleKind.Pickup;
            if (roll < 0.31f) return VehicleKind.Bus;
            if (roll < 0.34f) return VehicleKind.Taxi;
            return VehicleKind.Car;
        }

        private static VehicleAgent.Purpose PurposeFor(VehicleKind kind)
        {
            switch (kind)
            {
                case VehicleKind.Truck:
                case VehicleKind.Van: return VehicleAgent.Purpose.Delivery;
                case VehicleKind.Bus: return VehicleAgent.Purpose.Transit;
                case VehicleKind.Tractor:
                case VehicleKind.Harvester: return VehicleAgent.Purpose.Farm;
                case VehicleKind.PoliceCar:
                case VehicleKind.FireEngine:
                case VehicleKind.Ambulance: return VehicleAgent.Purpose.Emergency;
                default: return VehicleAgent.Purpose.Commute;
            }
        }

        private Mesh VehicleMesh(VehicleKind kind, int seed)
        {
            int variant = Mathf.Abs(seed) % 8;
            string key = "vehicle_" + kind + "_" + variant;

            Mesh mesh;
            if (_meshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = VehicleMeshFactory.BuildVehicle(kind, variant * 17 + (int)kind * 631);
            _meshCache[key] = mesh;
            return mesh;
        }

        public void RequestVehicleJourney(VehicleAgent agent)
        {
            if (agent == null) return;

            Coord start = GridMath.WorldToTile(agent.transform.position);
            if (!_roads.IsDrivable(start))
            {
                Coord nearest;
                if (!_finder.TryFindNearestRoad(start, false, 6, out nearest))
                {
                    // Stranded by a demolished road: retire it rather than leave it stuck.
                    _vehicles.Remove(agent);
                    Destroy(agent.gameObject);
                    return;
                }
                start = nearest;
                agent.transform.position = GridMath.TileCenter(start, _roads.SurfaceY(start));
            }

            Coord end = RandomDrivableTile();
            if (!end.IsValid || end == start) return;

            agent.SetDestination(start, end);
        }

        private Coord RandomDrivableTile()
        {
            // Bias towards the camera, because that is where agents are worth having.
            Vector3 focus = _camera != null ? CameraFocus() : Vector3.zero;
            Coord centre = GridMath.WorldToTile(focus);

            for (int attempt = 0; attempt < 40; attempt++)
            {
                Coord c;
                if (attempt < 28 && _grid.InBounds(centre))
                {
                    int radius = _rng.Range(4, 60);
                    float angle = _rng.Range(0f, Mathf.PI * 2f);
                    c = new Coord(
                        centre.X + Mathf.RoundToInt(Mathf.Cos(angle) * radius),
                        centre.Z + Mathf.RoundToInt(Mathf.Sin(angle) * radius));
                }
                else
                {
                    c = new Coord(_rng.Range(0, _grid.Width), _rng.Range(0, _grid.Depth));
                }

                if (_grid.InBounds(c) && _roads.IsDrivable(c)) return c;
            }
            return Coord.Invalid;
        }

        private Vector3 CameraFocus()
        {
            var plane = new Plane(Vector3.up, Vector3.zero);
            var ray = new Ray(_camera.transform.position, _camera.transform.forward);
            float d;
            if (plane.Raycast(ray, out d) && d < 500f) return ray.GetPoint(d);
            return _camera.transform.position;
        }

        private void RetireVehicle()
        {
            if (_vehicles.Count == 0) return;
            int index = _rng.Range(0, _vehicles.Count);
            VehicleAgent agent = _vehicles[index];
            _vehicles.RemoveAt(index);
            if (agent != null) Destroy(agent.gameObject);
        }

        // ---- Emergency dispatch -----------------------------------------------------------

        /// <summary>
        /// Sends an appropriate vehicle to an incident. The vehicle is spawned at the nearest
        /// station so it visibly comes from somewhere.
        /// </summary>
        public void Dispatch(VehicleKind kind, Coord target, string stationId)
        {
            BuildingInstance station = NearestBuilding(target, stationId);
            if (station == null) return;

            Coord start;
            if (!_finder.TryFindNearestRoad(station.FrontDoor.IsValid ? station.FrontDoor : station.Origin, false, 5, out start)) return;

            Coord end;
            if (!_finder.TryFindNearestRoad(target, false, 6, out end)) return;

            int seed = _rng.Range(0, 1000000);
            var go = new GameObject("Emergency " + kind);
            go.transform.SetParent(_vehicleRoot, false);
            go.transform.position = GridMath.TileCenter(start, _roads.SurfaceY(start));

            var bodyGo = new GameObject("Body");
            bodyGo.transform.SetParent(go.transform, false);
            var mf = bodyGo.AddComponent<MeshFilter>();
            var mr = bodyGo.AddComponent<MeshRenderer>();
            mf.sharedMesh = VehicleMesh(kind, seed);
            mr.sharedMaterial = MaterialLibrary.Emissive;

            var agent = go.AddComponent<VehicleAgent>();
            agent.Bind(this, _grid, _roads, _finder);
            agent.Setup(bodyGo.transform, kind, VehicleAgent.Purpose.Emergency, seed);
            agent.SetDestination(start, end);

            _vehicles.Add(agent);

            Accessibility.SoundCaptions.ShowAt("Siren", go.transform.position, Palette.UiDanger, 4f);
        }

        private BuildingInstance NearestBuilding(Coord near, string defId)
        {
            BuildingInstance best = null;
            float bestDistance = float.MaxValue;

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete) continue;
                if (!string.IsNullOrEmpty(defId) && b.Def.Id != defId) continue;

                float d = GridMath.DistanceSquared(near, b.Origin);
                if (d < bestDistance)
                {
                    bestDistance = d;
                    best = b;
                }
            }
            return best;
        }

        public void OnEmergencyArrived(VehicleAgent agent)
        {
            if (_incidents == null) return;

            Coord here = GridMath.WorldToTile(agent.transform.position);
            // Help whatever is burning nearby.
            foreach (Coord c in GridMath.Disc(here, 3f))
            {
                BuildingInstance b = _buildings.GetAt(c);
                if (b != null && b.OnFire) _incidents.AssistFire(b, 0.55f);
            }
        }

        // ---- Aircraft -----------------------------------------------------------------------

        private void SpawnAircraft()
        {
            if (_airports.Count == 0) return;

            BuildingInstance runway = NearestBuilding(_airports[0].Origin, "runway");
            if (runway == null) runway = _airports[_rng.Range(0, _airports.Count)];

            AircraftKind kind = _rng.Chance(0.6f) ? AircraftKind.Airliner
                              : (_rng.Chance(0.5f) ? AircraftKind.PropPlane : AircraftKind.Helicopter);
            int seed = _rng.Range(0, 1000000);

            var go = new GameObject("Aircraft");
            go.transform.SetParent(_aircraftRoot, false);

            var bodyGo = new GameObject("Body");
            bodyGo.transform.SetParent(go.transform, false);
            var mf = bodyGo.AddComponent<MeshFilter>();
            var mr = bodyGo.AddComponent<MeshRenderer>();
            mf.sharedMesh = AircraftMesh(kind, seed);
            mr.sharedMaterial = MaterialLibrary.Emissive;

            var agent = go.AddComponent<AircraftAgent>();
            agent.Bind(this, _grid);
            agent.Setup(kind, null, seed);

            // Fly down the long axis of the runway.
            Vector3 start, end;
            RunwayEnds(runway, out start, out end);
            agent.BeginDeparture(start, end, CityCentreGuess());

            _aircraft.Add(agent);
        }

        private void RunwayEnds(BuildingInstance runway, out Vector3 start, out Vector3 end)
        {
            int sx = runway.SizeX, sz = runway.SizeZ;
            Vector3 centre = runway.WorldCenter;

            if (sx >= sz)
            {
                start = centre + new Vector3(-sx * 0.45f, 0f, 0f);
                end = centre + new Vector3(sx * 0.45f, 0f, 0f);
            }
            else
            {
                start = centre + new Vector3(0f, 0f, -sz * 0.45f);
                end = centre + new Vector3(0f, 0f, sz * 0.45f);
            }

            start.y = _grid.SampleHeight(start) + 0.8f;
            end.y = _grid.SampleHeight(end) + 0.8f;
        }

        /// <summary>Rough centre of the built-up area, which is what aircraft circle.</summary>
        private Vector3 CityCentreGuess()
        {
            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            Vector3 sum = Vector3.zero;
            int count = 0;

            for (int i = 0; i < all.Count; i++)
            {
                if (all[i] == null) continue;
                sum += all[i].WorldCenter;
                count++;
            }

            if (count == 0) return new Vector3(_grid.Width * 0.5f, 0f, _grid.Depth * 0.5f);
            return sum / count;
        }

        private Mesh AircraftMesh(AircraftKind kind, int seed)
        {
            int variant = Mathf.Abs(seed) % 4;
            string key = "aircraft_" + kind + "_" + variant;

            Mesh mesh;
            if (_meshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = VehicleMeshFactory.BuildAircraft(kind, variant * 29 + (int)kind * 457);
            _meshCache[key] = mesh;
            return mesh;
        }

        public void OnAircraftLanded(AircraftAgent agent)
        {
            // Turn it around after a stand time, or retire it if the airport has gone.
            if (_airports.Count == 0)
            {
                _aircraft.Remove(agent);
                Destroy(agent.gameObject);
                return;
            }
            StartCoroutine(TurnaroundThenDepart(agent, Random.Range(12f, 40f)));
        }

        private System.Collections.IEnumerator TurnaroundThenDepart(AircraftAgent agent, float delay)
        {
            yield return new WaitForSeconds(delay);
            if (agent == null) yield break;
            if (_airports.Count == 0) yield break;

            BuildingInstance runway = NearestBuilding(_airports[0].Origin, "runway") ?? _airports[0];
            Vector3 start, end;
            RunwayEnds(runway, out start, out end);
            agent.BeginDeparture(start, end, CityCentreGuess());
        }

        // ---- Boats -------------------------------------------------------------------------

        private void SpawnBoat()
        {
            Coord start = Coord.Invalid;
            for (int attempt = 0; attempt < 60; attempt++)
            {
                Coord c = new Coord(_rng.Range(0, _grid.Width), _rng.Range(0, _grid.Depth));
                if (!_grid.InBounds(c)) continue;
                if (!_grid.Get(c).IsWater) continue;
                if (_grid.WaterDepthAt(c.X, c.Z) < 0.8f) continue;
                start = c;
                break;
            }
            if (!start.IsValid) return;

            BoatKind kind = _docks.Count > 0
                ? (_rng.Chance(0.4f) ? BoatKind.Barge : (_rng.Chance(0.5f) ? BoatKind.Ferry : BoatKind.FishingBoat))
                : (_rng.Chance(0.6f) ? BoatKind.FishingBoat : BoatKind.Sailboat);

            int seed = _rng.Range(0, 1000000);

            var go = new GameObject("Boat");
            go.transform.SetParent(_boatRoot, false);
            go.transform.position = GridMath.TileCenter(start, _grid.GetWaterLevel(start.X, start.Z));

            var hullGo = new GameObject("Hull");
            hullGo.transform.SetParent(go.transform, false);
            var mf = hullGo.AddComponent<MeshFilter>();
            var mr = hullGo.AddComponent<MeshRenderer>();
            mf.sharedMesh = BoatMesh(kind, seed);
            mr.sharedMaterial = MaterialLibrary.Opaque;

            var agent = go.AddComponent<BoatAgent>();
            agent.Bind(_grid);
            agent.Setup(hullGo.transform, kind, seed);

            _boats.Add(agent);
        }

        private Mesh BoatMesh(BoatKind kind, int seed)
        {
            int variant = Mathf.Abs(seed) % 4;
            string key = "boat_" + kind + "_" + variant;

            Mesh mesh;
            if (_meshCache.TryGetValue(key, out mesh) && mesh != null) return mesh;

            mesh = VehicleMeshFactory.BuildBoat(kind, variant * 37 + (int)kind * 211);
            _meshCache[key] = mesh;
            return mesh;
        }

        /// <summary>Removes every agent, for loading a new city.</summary>
        public void ClearAll()
        {
            for (int i = 0; i < _citizens.Count; i++) if (_citizens[i] != null) Destroy(_citizens[i].gameObject);
            for (int i = 0; i < _vehicles.Count; i++) if (_vehicles[i] != null) Destroy(_vehicles[i].gameObject);
            for (int i = 0; i < _aircraft.Count; i++) if (_aircraft[i] != null) Destroy(_aircraft[i].gameObject);
            for (int i = 0; i < _boats.Count; i++) if (_boats[i] != null) Destroy(_boats[i].gameObject);

            _citizens.Clear();
            _vehicles.Clear();
            _aircraft.Clear();
            _boats.Clear();
        }
    }
}
