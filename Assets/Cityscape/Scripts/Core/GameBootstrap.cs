using System.Collections.Generic;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Agents;
using Cityscape.Audio;
using Cityscape.Buildings;
using Cityscape.Farming;
using Cityscape.Meshes;
using Cityscape.Persistence;
using Cityscape.Progression;
using Cityscape.Simulation;
using Cityscape.UI;
using Cityscape.Util;
using Cityscape.Weather;
using Cityscape.World;

namespace Cityscape.Core
{
    /// <summary>
    /// Creates the entire game at runtime and wires it together.
    ///
    /// There are no prefabs and nothing to set up in the inspector: press Play in any scene and
    /// a city appears. That is deliberate - it means the repository is only source, and it means
    /// the dependency graph between the twenty-odd systems is written down here in one readable
    /// sequence rather than implied by what happens to be dragged into which field.
    /// </summary>
    public sealed class GameBootstrap : MonoBehaviour
    {
        [Header("World")]
        public TerrainSettings Terrain = new TerrainSettings();

        [Header("Start")]
        public int StartingFunds = 25000;
        public bool PlaceStarterRoad = true;

        [Header("Performance")]
        [Range(0.2f, 2f)] public float AgentDensity = 1f;

        [Header("Difficulty")]
        [Tooltip("Scales how often fires and crime occur. Zero disables incidents entirely.")]
        [Range(0f, 2f)] public float DisasterFrequency = 1f;

        /// <summary>Set by the front end so the options screen can offer a way back.</summary>
        public System.Action MainMenuRequested;

        // ---- Systems ---------------------------------------------------------------
        public WorldGrid Grid { get; private set; }
        public TerrainRenderer TerrainView { get; private set; }
        public RoadNetwork Roads { get; private set; }
        public BuildingRegistry Buildings { get; private set; }
        public ZoneSystem Zones { get; private set; }
        public FarmingSystem Farming { get; private set; }
        public CameraRig CameraRig { get; private set; }
        public GameClock Clock { get; private set; }
        public WeatherSystem WeatherSystem { get; private set; }
        public SkyController Sky { get; private set; }
        public AudioDirector Audio { get; private set; }
        public AgentManager Agents { get; private set; }
        public XpSystem Xp { get; private set; }

        public CityEconomy Economy { get; private set; }
        public CityPopulation Population { get; private set; }
        public CoverageFields Fields { get; private set; }
        public UtilityNetworks Utilities { get; private set; }
        public IncidentSystem Incidents { get; private set; }
        public Pathfinder Finder { get; private set; }
        public SaveSystem Save { get; private set; }

        // ---- UI -------------------------------------------------------------------
        private Canvas _canvas;
        private HudPanel _hud;
        private BuildToolbar _toolbar;
        private RadialPicker _picker;
        private MiniMap _minimap;
        private NotificationFeed _feed;
        private Tooltip _tooltip;
        private OptionsPanel _options;
        private SaveLoadPanel _savePanel;
        private AnnouncerView _announcerView;

        private PlacementController _placement;
        private InputRouter _input;

        private float _slowTickTimer;
        private const float SlowTickInterval = 0.5f;
        private float _dayAccumulator;

        // Startup is owned by AppRoot, which shows the front end first and creates this only
        // when a city is actually asked for. Dropping this component straight into a scene still
        // works and boots directly into a generated map, which is convenient while developing.

        private void Awake()
        {
            Application.targetFrameRate = 60;

            CreateWorld();
            CreateSystems();
            CreateCameraAndSky();
            CreateUi();
            CreateAgents();
            WireEverything();
            SeedStartingCity();

            Announcer.Say(
                "Cityscape. A new valley is ready. Press slash for the controls, or Q for the build wheel.",
                AnnouncePriority.Assertive);
        }

        // ---- Construction ---------------------------------------------------------------

        private void CreateWorld()
        {
            if (Terrain.Seed == 0) Terrain.Seed = Random.Range(1, int.MaxValue);
            Grid = TerrainGenerator.Generate(Terrain);

            var terrainGo = new GameObject("Terrain");
            terrainGo.transform.SetParent(transform, false);
            TerrainView = terrainGo.AddComponent<TerrainRenderer>();
            TerrainView.Initialise(Grid);

            var roadsGo = new GameObject("Roads");
            roadsGo.transform.SetParent(transform, false);
            Roads = roadsGo.AddComponent<RoadNetwork>();
            Roads.Initialise(Grid);
        }

        private void CreateSystems()
        {
            var registryGo = new GameObject("Building Registry");
            registryGo.transform.SetParent(transform, false);
            Buildings = registryGo.AddComponent<BuildingRegistry>();
            Buildings.Initialise(Grid, Roads, TerrainView);

            var zonesGo = new GameObject("Zoning");
            zonesGo.transform.SetParent(transform, false);
            Zones = zonesGo.AddComponent<ZoneSystem>();
            Zones.Initialise(Grid, Roads, Buildings, TerrainView, Terrain.Seed);

            var farmingGo = new GameObject("Farming");
            farmingGo.transform.SetParent(transform, false);
            Farming = farmingGo.AddComponent<FarmingSystem>();
            Farming.Initialise(Grid, TerrainView, Terrain.Seed);

            Clock = gameObject.AddComponent<GameClock>();

            Economy = new CityEconomy(StartingFunds);
            Fields = new CoverageFields(Grid, Buildings, Roads);
            Utilities = new UtilityNetworks(Grid, Roads, Buildings);
            Population = new CityPopulation(Buildings, Grid, Fields);
            Finder = new Pathfinder(Grid, Roads);
            Xp = new XpSystem();

            var effectsGo = new GameObject("Effects");
            effectsGo.transform.SetParent(transform, false);
            Incidents = new IncidentSystem(Grid, Buildings, Fields, effectsGo.transform, Terrain.Seed);
            Incidents.DisasterFrequency = DisasterFrequency;
        }

        private void CreateCameraAndSky()
        {
            Coord start = TerrainGenerator.FindStartingSite(Grid);

            var rigGo = new GameObject("Camera Rig");
            rigGo.transform.SetParent(transform, false);
            CameraRig = rigGo.AddComponent<CameraRig>();
            CameraRig.Initialise(Grid, start);

            var skyGo = new GameObject("Sky");
            skyGo.transform.SetParent(transform, false);
            Sky = skyGo.AddComponent<SkyController>();
            Sky.Initialise(Clock, CameraRig.Camera);

            var weatherGo = new GameObject("Weather");
            weatherGo.transform.SetParent(transform, false);
            WeatherSystem = weatherGo.AddComponent<WeatherSystem>();
            WeatherSystem.Initialise(Clock, Sky, Terrain.Seed);

            var audioGo = new GameObject("Audio");
            audioGo.transform.SetParent(transform, false);
            Audio = audioGo.AddComponent<AudioDirector>();
            Audio.Initialise(CameraRig.Camera, Grid, Roads, Buildings, WeatherSystem);
        }

        private void CreateUi()
        {
            // Event system, if the scene has not got one.
            if (EventSystem.current == null)
            {
                var esGo = new GameObject("EventSystem");
                esGo.transform.SetParent(transform, false);
                esGo.AddComponent<EventSystem>();
                esGo.AddComponent<StandaloneInputModule>();
            }

            var canvasGo = new GameObject("UI Canvas");
            canvasGo.transform.SetParent(transform, false);
            _canvas = canvasGo.AddComponent<Canvas>();
            _canvas.renderMode = RenderMode.ScreenSpaceOverlay;

            var scaler = canvasGo.AddComponent<CanvasScaler>();
            scaler.uiScaleMode = CanvasScaler.ScaleMode.ConstantPixelSize;
            scaler.scaleFactor = 1f;

            canvasGo.AddComponent<GraphicRaycaster>();

            // Accessibility services, which the UI reads from.
            var accessGo = new GameObject("Accessibility");
            accessGo.transform.SetParent(transform, false);
            accessGo.AddComponent<Announcer>();
            var captions = accessGo.AddComponent<SoundCaptions>();
            captions.SetCamera(CameraRig.Camera);

            _tooltip = canvasGo.AddComponent<Tooltip>();
            _tooltip.Build(canvasGo.transform);

            UiButton.Audio = Audio;
            UiButton.TooltipView = _tooltip;

            _hud = canvasGo.AddComponent<HudPanel>();
            _hud.Clock = Clock;
            _hud.Economy = Economy;
            _hud.Population = Population;
            _hud.Utilities = Utilities;
            _hud.Weather = WeatherSystem;
            _hud.Xp = Xp;
            _hud.Build(canvasGo.transform);

            _toolbar = canvasGo.AddComponent<BuildToolbar>();
            _toolbar.PlayerLevel = () => Xp.Level;
            _toolbar.Funds = () => Economy.Funds;
            _toolbar.Build(canvasGo.transform);

            _picker = canvasGo.AddComponent<RadialPicker>();
            _picker.Audio = Audio;
            _picker.Build(canvasGo.transform);

            _minimap = canvasGo.AddComponent<MiniMap>();
            _minimap.Build(canvasGo.transform, Grid, Roads, Buildings, CameraRig.Camera);

            _feed = canvasGo.AddComponent<NotificationFeed>();
            _feed.Build(canvasGo.transform);

            _options = canvasGo.AddComponent<OptionsPanel>();
            _options.Audio = Audio;
            _options.MainMenuRequested = () => { if (MainMenuRequested != null) MainMenuRequested(); };
            _options.Build(canvasGo.transform);

            _savePanel = canvasGo.AddComponent<SaveLoadPanel>();
            _savePanel.Audio = Audio;
            _savePanel.Build(canvasGo.transform);

            _announcerView = canvasGo.AddComponent<AnnouncerView>();
            _announcerView.Build(canvasGo.transform);
        }

        private void CreateAgents()
        {
            var agentsGo = new GameObject("Agents");
            agentsGo.transform.SetParent(transform, false);
            Agents = agentsGo.AddComponent<AgentManager>();
            Agents.DensityScale = AgentDensity;
            Agents.Initialise(Grid, Roads, Buildings, Finder, Incidents, CameraRig.Camera, Terrain.Seed);
        }

        /// <summary>
        /// Connects the systems. Everything above built itself; this is where they learn about
        /// each other, through small delegates rather than hard references, so any one of them
        /// can be tested or replaced on its own.
        /// </summary>
        private void WireEverything()
        {
            // ---- Placement -------------------------------------------------------
            var placementGo = new GameObject("Placement");
            placementGo.transform.SetParent(transform, false);
            _placement = placementGo.AddComponent<PlacementController>();
            _placement.Initialise(Grid, Roads, Buildings, Zones, Farming, TerrainView,
                                  CameraRig, Economy, Xp, Audio);
            _placement.Alert = PushAlert;
            _placement.CurrentSeason = () => Clock.Season;

            // ---- Saving ------------------------------------------------------------
            Save = gameObject.AddComponent<SaveSystem>();
            Save.Initialise(this, Audio);
            _savePanel.Saves = Save;

            // ---- Input -----------------------------------------------------------
            _input = gameObject.AddComponent<InputRouter>();
            _input.Initialise(CameraRig, _placement, _picker, _toolbar, _options, Clock, _hud);
            _input.SavePanel = _savePanel;
            _input.Saves = Save;
            _input.BuildWheelProvider = BuildBuildWheel;
            _input.OverlayWheelProvider = BuildOverlayWheel;
            _input.CropWheelProvider = BuildCropWheel;

            // ---- UI callbacks -------------------------------------------------------
            _toolbar.ToolSelected += _placement.SetTool;
            _hud.SpeedRequested = index => Clock.SpeedIndex = index;
            _hud.OverlayMenuRequested = () => _picker.Open(BuildOverlayWheel(), new Vector2(Screen.width * 0.5f, Screen.height * 0.5f), "Data view");
            _minimap.FocusRequested = tile => CameraRig.FocusOn(tile);
            _minimap.OverlayProvider = tile => OverlayColor(tile, TerrainView.Overlay);
            _feed.FocusRequested = tile => CameraRig.FocusOn(tile);

            // ---- Overlays -----------------------------------------------------------
            TerrainView.OverlayColorProvider = OverlayColor;

            // ---- Simulation providers -------------------------------------------------
            Zones.DemandProvider = Population.DemandFor;
            Zones.LandValueProvider = Fields.LandValue;
            Zones.ServiceCheck = ServiceCheckForGrowth;
            Zones.BuildingGrown += OnBuildingGrown;

            Farming.IrrigationCheck = Utilities.HasIrrigation;
            Farming.Harvested += OnHarvested;
            Farming.FieldHarvested += OnFieldHarvested;

            Incidents.Alert += OnIncidentAlert;
            Economy.Bankrupt += OnBankrupt;

            Xp.LevelUp += OnLevelUp;
            Xp.MilestoneAchieved += OnMilestone;

            Clock.DayElapsed += OnDayElapsed;
            Clock.SeasonChanged += OnSeasonChanged;

            // Keep the rain emitter over the camera.
            var precipitation = WeatherSystem.GetComponentInChildren<Precipitation>();
            if (precipitation != null) precipitation.Follow(CameraRig.Camera.transform);

            AccessibilitySettings.Instance.Changed += OnAccessibilityChanged;
        }

        private void OnDestroy()
        {
            AccessibilitySettings.Instance.Changed -= OnAccessibilityChanged;
        }

        /// <summary>Lays a short road and a farmhouse so the player is not staring at empty hills.</summary>
        private void SeedStartingCity()
        {
            if (!PlaceStarterRoad) return;

            Coord start = TerrainGenerator.FindStartingSite(Grid);

            // A short street through the starting site.
            for (int i = -5; i <= 5; i++)
                Roads.Place(new Coord(start.X + i, start.Z), RoadClass.Dirt);

            // A farmhouse beside it, which also gives the player something to orient from.
            BuildingDef farmhouse = BuildingDatabase.Get("farmhouse");
            if (farmhouse != null)
            {
                Coord origin = new Coord(start.X - 1, start.Z + 1);
                if (Buildings.Validate(farmhouse, origin, 0, 99, int.MaxValue) == BuildingRegistry.PlacementResult.Ok)
                {
                    BuildingInstance instance = Buildings.Place(farmhouse, origin, 0, 4242, true);
                    instance.FoodStored = 180f;
                    Population.AddFood(180f);
                }
            }

            CameraRig.FocusOn(start, true);
            PushAlert(new CityAlert
            {
                Title = "A place to begin",
                Detail = "A track and a farmhouse. Zone some land and lay a road to it.",
                Level = AlertLevel.Info,
                Location = start,
                HasLocation = true
            });
        }

        // ---- Tick ---------------------------------------------------------------------

        private void Update()
        {
            float days = Clock.DeltaDays;

            // Construction advances in real time so buildings visibly rise.
            if (days > 0f) AdvanceConstruction(days);

            _slowTickTimer -= Time.deltaTime;
            if (_slowTickTimer <= 0f)
            {
                _slowTickTimer = SlowTickInterval;
                SlowTick();
            }

            _dayAccumulator += days;
            if (_dayAccumulator >= 0.1f)
            {
                DayTick(_dayAccumulator);
                _dayAccumulator = 0f;
            }
        }

        private void AdvanceConstruction(float days)
        {
            IReadOnlyList<BuildingInstance> all = Buildings.Buildings;
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || b.IsComplete) continue;

                if (Buildings.AdvanceConstruction(b, days))
                {
                    Audio.PlayAt(SoundId.PlaceBuilding, b.WorldCenter, 0.7f);
                    if (!b.Def.IsGrowable)
                        PushAlert(new CityAlert
                        {
                            Title = b.Def.DisplayName + " finished",
                            Detail = "It is now in service.",
                            Level = AlertLevel.Good,
                            Location = b.Origin,
                            HasLocation = true
                        });
                }
            }
        }

        /// <summary>
        /// Recomputes everything that is derived rather than stored: the utility networks, the
        /// coverage and pollution fields, the zone totals and the UI. Called after loading a save,
        /// where the facts have changed wholesale and nothing downstream knows yet.
        /// </summary>
        public void RecomputeDerivedState()
        {
            Utilities.Recalculate();

            // Several passes, because land value chases desirability rather than snapping to it -
            // one pass would leave a loaded city looking uniformly mediocre for its first season.
            for (int i = 0; i < 6; i++) Fields.Recalculate(1f);

            Population.TickDay(0.0001f, Economy, Utilities, Roads);

            if (_toolbar != null) _toolbar.Refresh();
            if (_hud != null) _hud.Refresh();
            if (_minimap != null) _minimap.Redraw();
        }

        /// <summary>Utility networks and coverage, a couple of times a second.</summary>
        private void SlowTick()
        {
            Utilities.Recalculate();
            Fields.Recalculate(SlowTickInterval / GameClock.RealSecondsPerDay * Mathf.Max(1f, Clock.Speed));
        }

        /// <summary>The economy, population, farming and incidents, in fractions of a day.</summary>
        private void DayTick(float days)
        {
            Population.TickDay(days, Economy, Utilities, Roads);

            bool frost = Clock.IsFrosty();
            Farming.TickDay(days, Clock.Season, WeatherSystem.Rainfall, frost);

            Economy.TickDay(days, Buildings, Fields.AverageLandValue, Population.Happiness, _produceIncomeThisTick);
            _produceIncomeThisTick = 0f;

            Incidents.TickDay(days, WeatherSystem.Dryness);
            Zones.TickGrowth(Xp.Level);
            Zones.TickDecay(days, OnBuildingAbandoned);

            _toolbar.Refresh();
        }

        private float _produceIncomeThisTick;

        private void OnDayElapsed(int day)
        {
            Xp.EvaluateMilestones(BuildContext());

            // A small amount of XP for simply running a growing city.
            if (Population.Population > 0)
                Xp.Award(Mathf.Clamp(Population.Population / 50, 1, 40), "City growth");
        }

        private MilestoneContext BuildContext()
        {
            Dictionary<CropType, int> crops = Farming.CropBreakdown();

            int bridges = 0;
            for (int z = 0; z < Grid.Depth; z++)
                for (int x = 0; x < Grid.Width; x++)
                    if (Roads.ClassAt(new Coord(x, z)) == RoadClass.Bridge) bridges++;

            return new MilestoneContext
            {
                Population = Population.Population,
                Funds = Economy.Funds,
                Happiness = Population.Happiness,
                RoadTiles = Roads.TileCount,
                BuildingCount = Buildings.Buildings.Count,
                CultivatedTiles = Farming.CultivatedTiles(),
                FoodStores = Population.FoodStores,
                PowerSupply = Utilities.PowerSupply,
                AverageLandValue = Fields.AverageLandValue,
                AveragePollution = Fields.AveragePollution,
                EducationLevel = Population.EducationLevel,
                DistinctCropsGrown = crops.Count,
                BridgeCount = bridges,
                DayNumber = Clock.DayNumber,
                Buildings = Buildings
            };
        }

        private void OnSeasonChanged(Season season)
        {
            PushAlert(new CityAlert
            {
                Title = season + " has arrived",
                Detail = SeasonAdvice(season),
                Level = AlertLevel.Info
            });
        }

        private static string SeasonAdvice(Season season)
        {
            switch (season)
            {
                case Season.Spring: return "Sowing season. Most crops go in now.";
                case Season.Summer: return "Growth is fastest, and fire risk is highest.";
                case Season.Autumn: return "Harvest time. Get tender crops in before the frosts.";
                default: return "Little grows now. Live on what is in store.";
            }
        }

        // ---- Event handlers ---------------------------------------------------------------

        private void OnBuildingGrown(BuildingInstance instance)
        {
            // Zone growth is paid for by the private sector, not the city, so no debit here.
            Xp.Award(instance.Def.XpReward, "The city grew");
        }

        private void OnBuildingAbandoned(BuildingInstance instance)
        {
            PushAlert(new CityAlert
            {
                Title = "Building abandoned",
                Detail = instance.Def.DisplayName + " was left without services.",
                Level = AlertLevel.Warning,
                Location = instance.Origin,
                HasLocation = true
            });
        }

        private void OnHarvested(float food, float value)
        {
            Population.AddFood(food);
            _produceIncomeThisTick += value;
        }

        private void OnFieldHarvested(CropType crop, int tiles, float food)
        {
            Audio.PlayUi(SoundId.Harvest);
            PushAlert(new CityAlert
            {
                Title = "Harvest brought in",
                Detail = string.Format("{0} from {1} tiles: {2:0} units of food.",
                    CropDatabase.Get(crop).DisplayName, tiles, food),
                Level = AlertLevel.Good
            });
        }

        private void OnIncidentAlert(CityAlert alert)
        {
            PushAlert(alert);

            // Dispatch the appropriate service.
            if (alert.Title == "Fire!" && alert.HasLocation)
                Agents.Dispatch(VehicleKind.FireEngine, alert.Location, "fire_station");
        }

        private void OnBankrupt()
        {
            PushAlert(new CityAlert
            {
                Title = "The city is bankrupt",
                Detail = "Raise taxes, cut services or take a loan.",
                Level = AlertLevel.Critical
            });
        }

        private void OnLevelUp(int level)
        {
            Audio.PlayUi(SoundId.LevelUp);

            List<BuildingDef> unlocked = BuildingDatabase.UnlockedAtLevel(level);
            var names = new List<string>();
            for (int i = 0; i < unlocked.Count && i < 6; i++) names.Add(unlocked[i].DisplayName);

            string detail = names.Count > 0
                ? "Now available: " + string.Join(", ", names.ToArray())
                : "Your city has grown.";

            PushAlert(new CityAlert
            {
                Title = "Level " + level + " - " + Xp.LevelTitle(),
                Detail = detail,
                Level = AlertLevel.Good
            });

            _toolbar.Refresh();
        }

        private void OnMilestone(Milestone milestone)
        {
            Audio.PlayUi(SoundId.Milestone);
            PushAlert(new CityAlert
            {
                Title = milestone.Title,
                Detail = milestone.Description + " (+" + milestone.XpReward + " XP)",
                Level = AlertLevel.Good
            });
        }

        private void OnAccessibilityChanged()
        {
            // The UI is laid out in pixels, so a scale change means rebuilding it.
            if (_minimap != null) _minimap.Redraw();
            if (_toolbar != null) _toolbar.Refresh();
            if (_hud != null) _hud.Refresh();
        }

        private void PushAlert(CityAlert alert)
        {
            if (_feed != null) _feed.Push(alert);

            if (alert.Level >= AlertLevel.Warning && AccessibilitySettings.Instance.PauseOnAlert)
                Clock.SpeedIndex = 0;

            if (alert.Level >= AlertLevel.Warning) Audio.PlayUi(SoundId.Warning);
        }

        /// <summary>
        /// Decides whether a zone tile has enough services for something to grow on it. This is
        /// the gate that makes the player build infrastructure rather than just painting colour.
        /// </summary>
        private bool ServiceCheckForGrowth(Coord tile, ZoneType zone)
        {
            if (!Grid.IsRoadAdjacent(tile) && !Roads.HasRoad(tile))
            {
                // Allow a little slack: within two tiles of a road is close enough to start.
                bool nearRoad = false;
                foreach (Coord c in GridMath.Disc(tile, 2.5f))
                    if (Roads.AllowsFrontage(c)) { nearRoad = true; break; }
                if (!nearRoad) return false;
            }

            // Low-density housing and workshops can start without utilities; everything denser
            // needs power and water first.
            bool needsUtilities = zone != ZoneType.ResidentialLow && zone != ZoneType.Industrial;
            if (needsUtilities)
            {
                if (!Utilities.IsPowered(tile)) return false;
                if (!Utilities.IsWatered(tile)) return false;
            }

            // Nobody moves in next to a refinery.
            if (zone != ZoneType.Industrial && Fields.Pollution(tile) > 0.62f) return false;

            return true;
        }

        // ---- Overlay colours -----------------------------------------------------------------

        /// <summary>
        /// Colour for a tile in the active data view. Everything meaningful goes through the
        /// colour-vision adapter, and unserved areas are left transparent rather than painted a
        /// second colour, so the overlays stay readable.
        /// </summary>
        private Color OverlayColor(Coord tile, TerrainRenderer.OverlayMode mode)
        {
            if (!Grid.InBounds(tile)) return new Color(0f, 0f, 0f, 0f);
            ColorVisionMode cv = AccessibilitySettings.Instance.ColorMode;
            Tile t = Grid.Get(tile);

            switch (mode)
            {
                case TerrainRenderer.OverlayMode.Zones:
                    return ZoneSystem.ZoneColor(t.Zone, cv);

                case TerrainRenderer.OverlayMode.Power:
                    return UtilityOverlay(tile, Utilities.IsPowered(tile), cv);

                case TerrainRenderer.OverlayMode.Water:
                    return UtilityOverlay(tile, Utilities.IsWatered(tile), cv);

                case TerrainRenderer.OverlayMode.Sewage:
                    return UtilityOverlay(tile, Utilities.IsSewered(tile), cv);

                case TerrainRenderer.OverlayMode.Pollution:
                    return Gradient(Fields.Pollution(tile), Palette.UiPositive, Palette.UiDanger, cv);

                case TerrainRenderer.OverlayMode.LandValue:
                    return Gradient(Fields.LandValue(tile), Palette.Hex("5A4A6B"), Palette.Hex("E0C54A"), cv);

                case TerrainRenderer.OverlayMode.Fertility:
                    if (t.IsWater) return new Color(0f, 0f, 0f, 0f);
                    return Gradient(t.Fertility / 255f, Palette.Hex("8A7352"), Palette.Hex("5BC27A"), cv);

                case TerrainRenderer.OverlayMode.Fire:
                    return Gradient(Fields.Fire(tile), Palette.UiDanger, Palette.UiPositive, cv);

                case TerrainRenderer.OverlayMode.Police:
                    return Gradient(Fields.Police(tile), Palette.UiDanger, Palette.Hex("4F7FD4"), cv);

                case TerrainRenderer.OverlayMode.Education:
                    return Gradient(Fields.Education(tile), Palette.UiDanger, Palette.Hex("E0A046"), cv);

                case TerrainRenderer.OverlayMode.Health:
                    return Gradient(Fields.Health(tile), Palette.UiDanger, Palette.Hex("3FA896"), cv);

                case TerrainRenderer.OverlayMode.Traffic:
                    if (!Roads.HasRoad(tile)) return new Color(0f, 0f, 0f, 0f);
                    return Gradient(Roads.CongestionAt(tile), Palette.UiPositive, Palette.UiDanger, cv);

                case TerrainRenderer.OverlayMode.Happiness:
                    return Gradient(Fields.Desirability(tile), Palette.UiDanger, Palette.UiPositive, cv);

                default:
                    return new Color(0f, 0f, 0f, 0f);
            }
        }

        private Color UtilityOverlay(Coord tile, bool served, ColorVisionMode cv)
        {
            Tile t = Grid.Get(tile);
            bool relevant = t.BuildingId >= 0 || t.Zone != ZoneType.None || Roads.HasRoad(tile);
            if (!relevant || t.IsWater) return new Color(0f, 0f, 0f, 0f);

            Color c = ColorVision.Adapt(served ? Palette.UiPositive : Palette.UiDanger, cv);
            c.a = served ? 0.4f : 0.65f;
            return c;
        }

        private static Color Gradient(float value01, Color low, Color high, ColorVisionMode cv)
        {
            Color c = ColorVision.Adapt(Color.Lerp(low, high, Mathf.Clamp01(value01)), cv);
            c.a = 0.55f;
            return c;
        }

        // ---- Radial wheel contents -----------------------------------------------------------

        /// <summary>
        /// The build wheel: one wedge per category, each opening into its tools. This is the same
        /// data the toolbar shows, presented for a different hand.
        /// </summary>
        private List<RadialOption> BuildBuildWheel()
        {
            var categories = new List<RadialOption>();
            BuildCategory[] order =
            {
                BuildCategory.Zoning, BuildCategory.Roads, BuildCategory.Farming, BuildCategory.Power,
                BuildCategory.WaterWorks, BuildCategory.Services, BuildCategory.Education,
                BuildCategory.Leisure, BuildCategory.Transport, BuildCategory.Industry,
                BuildCategory.Terraform, BuildCategory.Demolish
            };

            for (int i = 0; i < order.Length; i++)
            {
                BuildCategory category = order[i];
                List<BuildingDef> defs = BuildingDatabase.InCategory(category);
                if (defs.Count == 0) continue;

                var children = new List<RadialOption>();
                for (int d = 0; d < defs.Count; d++)
                {
                    BuildingDef def = defs[d];
                    bool unlocked = def.RequiredLevel <= Xp.Level;
                    bool affordable = def.Cost <= Economy.Funds;

                    children.Add(new RadialOption
                    {
                        Id = def.Id,
                        Label = def.DisplayName,
                        Detail = unlocked ? def.Description : "Unlocks at level " + def.RequiredLevel,
                        Cost = def.Cost > 0 ? def.Cost + " cr" + (affordable ? "" : " (too dear)") : "",
                        Accent = def.IconColor,
                        Enabled = unlocked,
                        Shortcut = def.Shortcut,
                        OnChosen = () =>
                        {
                            _toolbar.SelectTool(def);
                            _placement.SetTool(def);
                        }
                    });
                }

                categories.Add(new RadialOption
                {
                    Id = category.ToString(),
                    Label = BuildToolbar.CategoryName(category),
                    Detail = children.Count + " tools",
                    Accent = defs[0].IconColor,
                    Children = children
                });
            }

            return categories;
        }

        private List<RadialOption> BuildOverlayWheel()
        {
            var options = new List<RadialOption>();

            AddOverlayOption(options, TerrainRenderer.OverlayMode.None, "Off", "Hide the data view", Palette.UiTextDim);
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Zones, "Zones", "What land is zoned for", Palette.UiPositive);
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Power, "Power", "Which tiles are on the grid", Palette.UiWarning);
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Water, "Water", "Mains water coverage", Palette.Hex("5CAFB8"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Sewage, "Sewage", "Waste network coverage", Palette.Hex("8C9E7A"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Pollution, "Pollution", "Air and ground pollution", Palette.UiDanger);
            AddOverlayOption(options, TerrainRenderer.OverlayMode.LandValue, "Land value", "What the ground is worth", Palette.Hex("E0C54A"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Fertility, "Soil", "Where crops will thrive", Palette.Hex("5BC27A"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Fire, "Fire cover", "Fire service reach", Palette.Hex("E05A4A"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Police, "Policing", "Police service reach", Palette.Hex("4F7FD4"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Education, "Schools", "School catchments", Palette.Hex("E0A046"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Health, "Health", "Healthcare reach", Palette.Hex("3FA896"));
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Traffic, "Traffic", "Where the jams are", Palette.UiDanger);
            AddOverlayOption(options, TerrainRenderer.OverlayMode.Happiness, "Desirability", "Where people want to be", Palette.UiAccent);

            return options;
        }

        private void AddOverlayOption(List<RadialOption> list, TerrainRenderer.OverlayMode mode, string label, string detail, Color accent)
        {
            list.Add(new RadialOption
            {
                Id = mode.ToString(),
                Label = label,
                Detail = detail,
                Accent = accent,
                OnChosen = () =>
                {
                    TerrainView.SetOverlay(mode);
                    _minimap.Redraw();
                    Announcer.Say(label + " view", AnnouncePriority.Normal);
                }
            });
        }

        private List<RadialOption> BuildCropWheel()
        {
            var options = new List<RadialOption>();
            List<CropDef> crops = CropDatabase.UnlockedFor(Xp.Level);
            Season season = Clock.Season;

            for (int i = 0; i < crops.Count; i++)
            {
                CropDef def = crops[i];
                bool inSeason = CropDatabase.CanSow(def.Type, season);

                options.Add(new RadialOption
                {
                    Id = def.Type.ToString(),
                    Label = def.DisplayName,
                    Detail = def.Blurb + (inSeason ? "" : "  Out of season."),
                    Cost = def.SeedCost + " cr/tile",
                    Accent = def.ProduceColor,
                    Enabled = inSeason,
                    OnChosen = () => _placement.SetCrop(def.Type)
                });
            }

            return options;
        }
    }
}
