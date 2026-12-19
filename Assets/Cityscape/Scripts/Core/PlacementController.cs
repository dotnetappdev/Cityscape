using System.Collections.Generic;
using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Buildings;
using Cityscape.Farming;
using Cityscape.Meshes;
using Cityscape.Simulation;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Core
{
    /// <summary>
    /// Everything that happens when the player holds a tool and clicks on the world.
    ///
    /// One class handles all of it - buildings, roads, zone painting, terraforming, demolition
    /// and sowing crops - because they share the same three problems: show a ghost of what is
    /// about to happen, decide whether it is allowed, and support dragging. Splitting them up
    /// just means solving those three things five times.
    /// </summary>
    public sealed class PlacementController : MonoBehaviour
    {
        private WorldGrid _grid;
        private RoadNetwork _roads;
        private BuildingRegistry _buildings;
        private ZoneSystem _zones;
        private FarmingSystem _farming;
        private TerrainRenderer _terrain;
        private CameraRig _camera;
        private CityEconomy _economy;
        private Progression.XpSystem _xp;
        private AudioDirector _audio;

        // ---- Active tool -----------------------------------------------------------
        public BuildingDef ActiveTool { get; private set; }
        public CropType ActiveCrop { get; private set; } = CropType.Wheat;
        public int Rotation { get; private set; }

        private GameObject _ghost;
        private MeshFilter _ghostFilter;
        private MeshRenderer _ghostRenderer;
        private readonly List<GameObject> _dragGhosts = new List<GameObject>();

        private bool _dragging;
        private Coord _dragStart;
        private Coord _lastHovered = Coord.Invalid;
        private readonly List<Coord> _dragPath = new List<Coord>(128);

        /// <summary>Set by the bootstrap so it can relay what happened.</summary>
        public System.Action<CityAlert> Alert;
        public System.Func<Season> CurrentSeason;

        public void Initialise(WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings, ZoneSystem zones,
                               FarmingSystem farming, TerrainRenderer terrain, CameraRig camera,
                               CityEconomy economy, Progression.XpSystem xp, AudioDirector audio)
        {
            _grid = grid;
            _roads = roads;
            _buildings = buildings;
            _zones = zones;
            _farming = farming;
            _terrain = terrain;
            _camera = camera;
            _economy = economy;
            _xp = xp;
            _audio = audio;

            CreateGhost();
        }

        private void CreateGhost()
        {
            _ghost = new GameObject("Placement Ghost");
            _ghost.transform.SetParent(transform, false);
            _ghostFilter = _ghost.AddComponent<MeshFilter>();
            _ghostRenderer = _ghost.AddComponent<MeshRenderer>();
            _ghostRenderer.sharedMaterial = MaterialLibrary.GhostValid;
            _ghostRenderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            _ghost.SetActive(false);
        }

        // ---- Tool selection -----------------------------------------------------------

        public void SetTool(BuildingDef def)
        {
            ActiveTool = def;
            Rotation = 0;
            ClearDragGhosts();

            if (def == null)
            {
                _ghost.SetActive(false);
                return;
            }

            RefreshGhostMesh();
        }

        public void SetCrop(CropType crop)
        {
            ActiveCrop = crop;
            Announcer.Say(CropDatabase.Get(crop).DisplayName + " selected for sowing", AnnouncePriority.Normal);
        }

        public void RotateTool(int steps)
        {
            if (ActiveTool == null || !ActiveTool.Rotatable) return;
            Rotation = (Rotation + steps) & 3;
            Announcer.SayPolite("Rotated to " + (Rotation * 90) + " degrees");
        }

        public void Cancel()
        {
            _dragging = false;
            ClearDragGhosts();
            SetTool(null);
        }

        private void RefreshGhostMesh()
        {
            if (ActiveTool == null) return;

            // Tools with no building of their own get a simple footprint marker.
            if (ActiveTool.IsZoneTool || ActiveTool.IsRoadTool ||
                ActiveTool.Category == BuildCategory.Terraform || ActiveTool.Category == BuildCategory.Demolish)
            {
                _ghostFilter.sharedMesh = FootprintMesh();
            }
            else
            {
                _ghostFilter.sharedMesh = BuildingMeshFactory.Build(ActiveTool, 12345);
            }
        }

        private static Mesh _footprintMesh;
        private static Mesh FootprintMesh()
        {
            if (_footprintMesh != null) return _footprintMesh;

            var mb = new MeshBuilder();
            mb.FaceShading = false;
            mb.AddBox(new Vector3(0f, 0.08f, 0f), new Vector3(0.94f, 0.16f, 0.94f), Color.white);
            _footprintMesh = mb.ToMesh("FootprintGhost");
            return _footprintMesh;
        }

        // ---- Per-frame ------------------------------------------------------------------

        private void Update()
        {
            if (ActiveTool == null)
            {
                _ghost.SetActive(false);
                return;
            }

            Coord tile;
            if (!_camera.TryGetCursorTile(out tile))
            {
                _ghost.SetActive(false);
                return;
            }

            if (tile != _lastHovered)
            {
                _lastHovered = tile;
                AnnounceHover(tile);
            }

            UpdateGhost(tile);
            if (_dragging) UpdateDragPreview(tile);
        }

        private void AnnounceHover(Coord tile)
        {
            if (!AccessibilitySettings.Instance.ScreenReaderAnnouncements) return;

            Tile t = _grid.Get(tile);
            string building = null;
            BuildingInstance b = _buildings.GetAt(tile);
            if (b != null) building = b.Def.DisplayName + (b.IsComplete ? "" : " under construction");

            string road = _roads.HasRoad(tile) ? _roads.ClassAt(tile).ToString() : null;
            string zone = t.Zone == ZoneType.None ? null : t.Zone.ToString();

            Announcer.SayPolite(Announcer.DescribeTile(tile, t.Terrain.ToString(), zone, building, road, t.Fertility));
        }

        /// <summary>Positions the ghost and colours it by whether the placement is legal.</summary>
        private void UpdateGhost(Coord tile)
        {
            Coord origin = OriginFor(tile);

            int sizeX = (Rotation % 2 == 0) ? ActiveTool.SizeX : ActiveTool.SizeZ;
            int sizeZ = (Rotation % 2 == 0) ? ActiveTool.SizeZ : ActiveTool.SizeX;

            float y = _grid.Get(tile).Height;
            _ghost.SetActive(true);
            _ghost.transform.position = new Vector3(origin.X + sizeX * 0.5f, y, origin.Z + sizeZ * 0.5f);
            _ghost.transform.rotation = Quaternion.Euler(0f, Rotation * 90f, 0f);

            bool valid = IsValidHere(tile, origin);
            _ghostRenderer.sharedMaterial = valid ? MaterialLibrary.GhostValid : MaterialLibrary.GhostBlocked;

            // Zone and road tools use the simple marker, scaled to the brush.
            if (ActiveTool.IsZoneTool || ActiveTool.IsRoadTool ||
                ActiveTool.Category == BuildCategory.Terraform || ActiveTool.Category == BuildCategory.Demolish)
            {
                _ghost.transform.position = GridMath.TileCenter(tile, y);
                _ghost.transform.localScale = Vector3.one;
            }
            else
            {
                _ghost.transform.localScale = Vector3.one;
            }
        }

        private Coord OriginFor(Coord tile)
        {
            if (ActiveTool == null) return tile;

            int sizeX = (Rotation % 2 == 0) ? ActiveTool.SizeX : ActiveTool.SizeZ;
            int sizeZ = (Rotation % 2 == 0) ? ActiveTool.SizeZ : ActiveTool.SizeX;

            // Centre the footprint under the cursor, which is what players expect.
            return new Coord(tile.X - sizeX / 2, tile.Z - sizeZ / 2);
        }

        private bool IsValidHere(Coord tile, Coord origin)
        {
            if (ActiveTool.Category == BuildCategory.Demolish)
                return _buildings.GetAt(tile) != null || _roads.HasRoad(tile) || _grid.Get(tile).Zone != ZoneType.None;

            if (ActiveTool.Category == BuildCategory.Terraform)
                return _grid.InBounds(tile);

            if (ActiveTool.IsRoadTool)
            {
                Tile t = _grid.Get(tile);
                bool bridge = RoadNetwork.ClassForTool(ActiveTool.Id) == RoadClass.Bridge;
                if (t.IsWater != bridge) return false;
                return t.BuildingId < 0;
            }

            if (ActiveTool.IsZoneTool)
            {
                Tile t = _grid.Get(tile);
                if (t.IsWater || (t.Flags & TileFlags.Blocked) != 0) return false;
                if (t.BuildingId >= 0 || _roads.HasRoad(tile)) return false;
                ZoneType zone = BuildingDatabase.ZoneFor(ActiveTool);
                if (zone == ZoneType.Farmland && t.Fertility < 40) return false;
                return true;
            }

            int level = _xp != null ? _xp.Level : 99;
            int funds = _economy != null ? _economy.Funds : int.MaxValue;
            return _buildings.Validate(ActiveTool, origin, Rotation, level, funds) == BuildingRegistry.PlacementResult.Ok;
        }

        // ---- Clicking and dragging -------------------------------------------------------

        public void BeginDrag()
        {
            if (ActiveTool == null) return;

            Coord tile;
            if (!_camera.TryGetCursorTile(out tile)) return;

            _dragging = true;
            _dragStart = tile;

            // Single-shot tools act immediately on press.
            if (!SupportsDrag()) Apply(tile);
        }

        public void EndDrag()
        {
            if (!_dragging) return;
            _dragging = false;

            Coord tile;
            if (_camera.TryGetCursorTile(out tile) && SupportsDrag())
                ApplyDrag(_dragStart, tile);

            ClearDragGhosts();
        }

        private bool SupportsDrag()
        {
            if (ActiveTool == null) return false;
            return ActiveTool.IsRoadTool
                || ActiveTool.IsZoneTool
                || ActiveTool.Category == BuildCategory.Terraform
                || ActiveTool.Category == BuildCategory.Demolish;
        }

        /// <summary>Shows a translucent marker on every tile a drag would affect.</summary>
        private void UpdateDragPreview(Coord current)
        {
            if (!SupportsDrag()) return;

            BuildDragPath(_dragStart, current);
            EnsureDragGhosts(_dragPath.Count);

            for (int i = 0; i < _dragPath.Count; i++)
            {
                Coord c = _dragPath[i];
                GameObject ghost = _dragGhosts[i];
                ghost.SetActive(true);
                ghost.transform.position = GridMath.TileCenter(c, _grid.Get(c).Height);

                bool valid = IsValidHere(c, c);
                ghost.GetComponent<MeshRenderer>().sharedMaterial =
                    valid ? MaterialLibrary.GhostValid : MaterialLibrary.GhostBlocked;
            }

            for (int i = _dragPath.Count; i < _dragGhosts.Count; i++)
                _dragGhosts[i].SetActive(false);
        }

        /// <summary>
        /// Roads drag as an elbow - along one axis then the other - which is what makes laying a
        /// grid quick. Zones and terraform drag as a filled rectangle.
        /// </summary>
        private void BuildDragPath(Coord from, Coord to)
        {
            _dragPath.Clear();

            if (ActiveTool.IsRoadTool)
            {
                bool xFirst = Mathf.Abs(to.X - from.X) >= Mathf.Abs(to.Z - from.Z);
                GridMath.ElbowPath(from, to, xFirst, _dragPath);
            }
            else
            {
                foreach (Coord c in GridMath.Rect(from, to))
                {
                    _dragPath.Add(c);
                    if (_dragPath.Count > 2500) break;   // sanity cap on a huge drag
                }
            }
        }

        private void EnsureDragGhosts(int count)
        {
            while (_dragGhosts.Count < count && _dragGhosts.Count < 2500)
            {
                var go = new GameObject("DragGhost");
                go.transform.SetParent(transform, false);
                var mf = go.AddComponent<MeshFilter>();
                var mr = go.AddComponent<MeshRenderer>();
                mf.sharedMesh = FootprintMesh();
                mr.sharedMaterial = MaterialLibrary.GhostValid;
                mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
                _dragGhosts.Add(go);
            }
        }

        private void ClearDragGhosts()
        {
            for (int i = 0; i < _dragGhosts.Count; i++)
                if (_dragGhosts[i] != null) _dragGhosts[i].SetActive(false);
        }

        private void ApplyDrag(Coord from, Coord to)
        {
            BuildDragPath(from, to);

            int applied = 0;
            int spent = 0;

            for (int i = 0; i < _dragPath.Count; i++)
            {
                int cost;
                if (ApplyAt(_dragPath[i], out cost))
                {
                    applied++;
                    spent += cost;
                }
            }

            if (applied == 0) return;

            PlaySound();
            Announcer.Say(string.Format("{0} tiles, {1} credits", applied, spent), AnnouncePriority.Normal);
        }

        private void Apply(Coord tile)
        {
            int cost;
            if (!ApplyAt(tile, out cost)) return;
            PlaySound();
        }

        private void PlaySound()
        {
            if (_audio == null || ActiveTool == null) return;

            Vector3 at = GridMath.TileCenter(_lastHovered, _grid.Get(_lastHovered).Height);

            if (ActiveTool.Category == BuildCategory.Demolish)
            {
                _audio.PlayAt(SoundId.Demolish, at, 1f, "Demolition", Palette.UiDanger);
                _camera.Shake(0.5f);
            }
            else if (ActiveTool.IsRoadTool) _audio.PlayAt(SoundId.PlaceRoad, at);
            else if (ActiveTool.IsZoneTool) _audio.PlayUi(SoundId.UiClick);
            else _audio.PlayAt(SoundId.PlaceBuilding, at, 1f, "Construction", Palette.UiAccent);
        }

        /// <summary>
        /// The single place anything is actually built, painted, dug or destroyed. Returns the
        /// amount spent so a drag can total it up.
        /// </summary>
        private bool ApplyAt(Coord tile, out int cost)
        {
            cost = 0;
            if (ActiveTool == null || !_grid.InBounds(tile)) return false;

            // ---- Demolish -------------------------------------------------------
            if (ActiveTool.Category == BuildCategory.Demolish)
                return Demolish(tile);

            // ---- Terraform ------------------------------------------------------
            if (ActiveTool.Category == BuildCategory.Terraform)
                return Terraform(tile, out cost);

            // ---- Roads ----------------------------------------------------------
            if (ActiveTool.IsRoadTool)
            {
                if (!_economy.CanAfford(ActiveTool.Cost)) return Deny("Not enough money");

                RoadClass roadClass = RoadNetwork.ClassForTool(ActiveTool.Id);
                if (!_roads.Place(tile, roadClass)) return false;

                _economy.Debit(ActiveTool.Cost);
                cost = ActiveTool.Cost;
                _terrain.MarkTileDirty(tile);
                _farming.ClearTile(tile);
                if (_xp != null) _xp.Award(ActiveTool.XpReward, "Road built");
                return true;
            }

            // ---- Zoning -----------------------------------------------------------
            if (ActiveTool.IsZoneTool)
            {
                if (!_economy.CanAfford(ActiveTool.Cost)) return Deny("Not enough money");

                ZoneType zone = BuildingDatabase.ZoneFor(ActiveTool);
                if (!_zones.Paint(tile, zone)) return false;

                _economy.Debit(ActiveTool.Cost);
                cost = ActiveTool.Cost;
                if (zone != ZoneType.Farmland) _farming.ClearTile(tile);
                if (_xp != null) _xp.Award(ActiveTool.XpReward, "Land zoned");
                return true;
            }

            // ---- Buildings ----------------------------------------------------------
            Coord origin = OriginFor(tile);
            int level = _xp != null ? _xp.Level : 99;
            var result = _buildings.Validate(ActiveTool, origin, Rotation, level, _economy.Funds);

            if (result != BuildingRegistry.PlacementResult.Ok)
                return Deny(BuildingRegistry.DescribeResult(result));

            _economy.Debit(ActiveTool.Cost);
            cost = ActiveTool.Cost;

            int seed = Mathf.Abs((origin.X * 73856093) ^ (origin.Z * 19349663));
            BuildingInstance instance = _buildings.Place(ActiveTool, origin, Rotation, seed);

            // Clear any crop the building is standing on.
            foreach (Coord c in GridMath.Footprint(origin, instance.SizeX, instance.SizeZ))
                _farming.ClearTile(c);

            if (_xp != null) _xp.Award(ActiveTool.XpReward, ActiveTool.DisplayName + " built");

            RaiseAlert(new CityAlert
            {
                Title = ActiveTool.DisplayName + " started",
                Detail = "Construction is under way.",
                Level = AlertLevel.Info,
                Location = origin,
                HasLocation = true
            });

            return true;
        }

        private bool Demolish(Coord tile)
        {
            BuildingInstance building = _buildings.GetAt(tile);
            if (building != null)
            {
                int refund = _buildings.Demolish(building);
                _economy.Credit(refund);

                foreach (Coord c in GridMath.Footprint(building.Origin, building.SizeX, building.SizeZ))
                    _farming.ClearTile(c);

                Announcer.Say(building.Def.DisplayName + " demolished, " + refund + " credits refunded",
                    AnnouncePriority.Normal);
                return true;
            }

            if (_roads.Remove(tile))
            {
                _terrain.MarkTileDirty(tile);
                return true;
            }

            if (_grid.Get(tile).Zone != ZoneType.None)
            {
                _zones.Clear(tile);
                _farming.ClearTile(tile);
                return true;
            }

            // Clearing trees counts as demolition too.
            ref Tile t = ref _grid.At(tile.X, tile.Z);
            if (t.TreeDensity > 0)
            {
                t.TreeDensity = 0;
                if (t.Terrain == TerrainType.Forest) t.Terrain = TerrainType.Grass;
                _terrain.MarkTileDirty(tile);
                return true;
            }

            return false;
        }

        private bool Terraform(Coord tile, out int cost)
        {
            cost = ActiveTool.Cost;
            if (!_economy.CanAfford(cost))
            {
                cost = 0;
                return Deny("Not enough money");
            }

            const float step = 0.6f;

            switch (ActiveTool.Id)
            {
                case "terrain_raise":
                    AdjustCorners(tile, step);
                    break;

                case "terrain_lower":
                    AdjustCorners(tile, -step);
                    break;

                case "terrain_level":
                    _grid.LevelFootprint(tile, 1, 1);
                    break;

                case "plant_trees":
                {
                    ref Tile t = ref _grid.At(tile.X, tile.Z);
                    if (t.IsWater) { cost = 0; return false; }
                    t.TreeDensity = (byte)Mathf.Min(255, t.TreeDensity + 90);
                    if (t.TreeDensity > 120) t.Terrain = TerrainType.Forest;
                    break;
                }

                default:
                    cost = 0;
                    return false;
            }

            _economy.Debit(cost);

            // Re-derive tile heights and flood anything that dropped below sea level.
            _grid.RebuildTileHeights();
            UpdateWaterAfterTerraform(tile);
            _terrain.MarkAreaDirty(new Coord(tile.X - 1, tile.Z - 1), 3, 3);

            return true;
        }

        private void AdjustCorners(Coord tile, float delta)
        {
            for (int dz = 0; dz <= 1; dz++)
                for (int dx = 0; dx <= 1; dx++)
                    _grid.SetCorner(tile.X + dx, tile.Z + dz, _grid.GetCorner(tile.X + dx, tile.Z + dz) + delta);
        }

        /// <summary>Digging below sea level floods; filling above it drains.</summary>
        private void UpdateWaterAfterTerraform(Coord centre)
        {
            foreach (Coord c in GridMath.Rect(new Coord(centre.X - 2, centre.Z - 2), new Coord(centre.X + 2, centre.Z + 2)))
            {
                if (!_grid.InBounds(c)) continue;
                ref Tile t = ref _grid.At(c.X, c.Z);

                if (t.Height < WorldGrid.SeaLevel && !t.IsWater)
                {
                    t.Flags |= TileFlags.Water;
                    _grid.SetWaterLevel(c.X, c.Z, WorldGrid.SeaLevel);
                    t.Terrain = TerrainType.ShallowWater;
                    t.Zone = ZoneType.None;
                }
                else if (t.Height > _grid.GetWaterLevel(c.X, c.Z) && t.IsWater)
                {
                    t.Flags &= ~(TileFlags.Water | TileFlags.River);
                    t.Terrain = TerrainType.Soil;
                }
            }
        }

        private bool Deny(string reason)
        {
            if (_audio != null) _audio.PlayUi(SoundId.UiError);
            Announcer.Say(reason, AnnouncePriority.Assertive);
            return false;
        }

        private void RaiseAlert(CityAlert alert)
        {
            if (Alert != null) Alert(alert);
        }

        // ---- Sowing ---------------------------------------------------------------------

        /// <summary>Sows the field under the cursor with the currently chosen crop.</summary>
        public void SowFieldAtCursor()
        {
            Coord tile;
            if (!_camera.TryGetCursorTile(out tile)) return;

            Season season = CurrentSeason != null ? CurrentSeason() : Season.Spring;
            int level = _xp != null ? _xp.Level : 99;

            string reason;
            int sown = _farming.SowField(tile, ActiveCrop, season, level, out reason);

            if (sown <= 0)
            {
                Deny(reason ?? "Cannot sow here");
                return;
            }

            CropDef def = CropDatabase.Get(ActiveCrop);
            int cost = def.SeedCost * sown;

            if (!_economy.TrySpend(cost))
            {
                Deny("Not enough money for seed");
                return;
            }

            if (_audio != null)
                _audio.PlayAt(SoundId.Sow, GridMath.TileCenter(tile, _grid.Get(tile).Height), 1f, "Sowing", Palette.UiPositive);

            if (_xp != null) _xp.Award(sown, "Field sown");

            Announcer.Say(string.Format("{0} sown across {1} tiles for {2} credits",
                def.DisplayName, sown, cost), AnnouncePriority.Normal);
        }
    }
}
