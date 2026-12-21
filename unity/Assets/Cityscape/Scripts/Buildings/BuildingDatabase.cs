using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Buildings
{
    /// <summary>
    /// The catalogue of everything the player can place, including the zone-painting and road
    /// tools so the UI can treat them all the same way.
    ///
    /// Unlock levels are the spine of the progression curve: a new player gets dirt roads,
    /// cottages and a well, and works up to nuclear plants and international airports.
    /// </summary>
    public static class BuildingDatabase
    {
        private static Dictionary<string, BuildingDef> _byId;
        private static List<BuildingDef> _all;

        public static IReadOnlyList<BuildingDef> All { get { EnsureBuilt(); return _all; } }

        public static BuildingDef Get(string id)
        {
            EnsureBuilt();
            BuildingDef def;
            return _byId.TryGetValue(id, out def) ? def : null;
        }

        public static List<BuildingDef> InCategory(BuildCategory category, int maxLevel = int.MaxValue)
        {
            EnsureBuilt();
            var result = new List<BuildingDef>();
            for (int i = 0; i < _all.Count; i++)
                if (_all[i].Category == category && _all[i].RequiredLevel <= maxLevel && !_all[i].IsGrowable)
                    result.Add(_all[i]);
            return result;
        }

        /// <summary>Everything newly available at a given level - used by the level-up notice.</summary>
        public static List<BuildingDef> UnlockedAtLevel(int level)
        {
            EnsureBuilt();
            var result = new List<BuildingDef>();
            for (int i = 0; i < _all.Count; i++)
                if (_all[i].RequiredLevel == level && !_all[i].IsGrowable) result.Add(_all[i]);
            return result;
        }

        /// <summary>The zone type a zoning tool paints, or None.</summary>
        public static ZoneType ZoneFor(BuildingDef def)
        {
            if (def == null || !def.IsZoneTool) return ZoneType.None;
            switch (def.Id)
            {
                case "zone_res_low": return ZoneType.ResidentialLow;
                case "zone_res_med": return ZoneType.ResidentialMedium;
                case "zone_res_high": return ZoneType.ResidentialHigh;
                case "zone_com_low": return ZoneType.CommercialLow;
                case "zone_com_high": return ZoneType.CommercialHigh;
                case "zone_office": return ZoneType.Office;
                case "zone_industry": return ZoneType.Industrial;
                case "zone_farm": return ZoneType.Farmland;
                case "zone_park": return ZoneType.Park;
                default: return ZoneType.None;
            }
        }

        private static void EnsureBuilt()
        {
            if (_byId != null) return;
            _all = new List<BuildingDef>();
            _byId = new Dictionary<string, BuildingDef>();

            BuildZoning();
            BuildRoads();
            BuildFarming();
            BuildPower();
            BuildWaterWorks();
            BuildServices();
            BuildEducation();
            BuildLeisure();
            BuildTransport();
            BuildIndustry();
            BuildTools();
            BuildGrowables();
        }

        private static void Add(BuildingDef def)
        {
            _all.Add(def);
            _byId[def.Id] = def;
        }

        // ---- Zoning ---------------------------------------------------------------------

        private static void BuildZoning()
        {
            AddZone("zone_res_low", "Low-density housing", Palette.Hex("5BC27A"), 0, 8,
                "Cottages and houses. Grows slowly, asks little of your services.");
            AddZone("zone_res_med", "Medium-density housing", Palette.Hex("3FA862"), 2, 14,
                "Townhouses and small blocks. Needs schools and a water main.");
            AddZone("zone_res_high", "High-density housing", Palette.Hex("2E8C52"), 5, 22,
                "Apartment towers. Enormous demand on power, water and transit.");
            AddZone("zone_com_low", "Local shops", Palette.Hex("4FA8D4"), 1, 10,
                "Corner shops and cafes serving the streets around them.");
            AddZone("zone_com_high", "Commercial centre", Palette.Hex("3A86B5"), 4, 18,
                "Department stores and nightlife. Wants footfall and parking.");
            AddZone("zone_office", "Offices", Palette.Hex("7A8CD4"), 6, 20,
                "Clean jobs for educated residents. No pollution, high land value.");
            AddZone("zone_industry", "Industry", Palette.Hex("D4A03A"), 1, 16,
                "Workshops and factories. Jobs for everyone, smoke for the neighbours.");
            AddZone("zone_farm", "Farmland", Palette.Hex("C2B45A"), 0, 6,
                "Mark fields for cultivation, then choose what to sow in each one.");
            AddZone("zone_park", "Parkland", Palette.Hex("8FD46A"), 0, 6,
                "Protected green space. Lifts land value and happiness nearby.");
        }

        private static void AddZone(string id, string name, Color color, int level, int cost, string description)
        {
            Add(new BuildingDef
            {
                Id = id,
                DisplayName = name,
                Category = BuildCategory.Zoning,
                IsZoneTool = true,
                SizeX = 1,
                SizeZ = 1,
                Cost = cost,
                UpkeepPerDay = 0,
                RequiresRoad = false,
                RequiresFlat = false,
                MaxSlope = 1.8f,
                Rotatable = false,
                RequiredLevel = level,
                XpReward = 1,
                IconColor = color,
                Description = description
            });
        }

        // ---- Roads ----------------------------------------------------------------------

        private static void BuildRoads()
        {
            Add(new BuildingDef
            {
                Id = "road_dirt", DisplayName = "Dirt track", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 4, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 2.2f, Rotatable = false, RequiredLevel = 0, XpReward = 1,
                IconColor = Palette.Hex("8A7352"),
                Description = "Cheap and slow. Good enough for farm access.", Shortcut = "1"
            });
            Add(new BuildingDef
            {
                Id = "road_street", DisplayName = "Street", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 10, UpkeepPerDay = 1, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 1.9f, Rotatable = false, RequiredLevel = 0, XpReward = 1,
                IconColor = Palette.Hex("5A5F66"),
                Description = "The everyday two-lane street. Carries houses and shops.", Shortcut = "2"
            });
            Add(new BuildingDef
            {
                Id = "road_avenue", DisplayName = "Avenue", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 26, UpkeepPerDay = 3, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 1.5f, Rotatable = false, RequiredLevel = 3, XpReward = 2,
                IconColor = Palette.Hex("44484E"),
                Description = "Four lanes and a planted median. Moves real traffic.", Shortcut = "3"
            });
            Add(new BuildingDef
            {
                Id = "road_highway", DisplayName = "Highway", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 70, UpkeepPerDay = 8, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 1.1f, Rotatable = false, RequiredLevel = 7, XpReward = 4,
                IconColor = Palette.Hex("32363B"),
                Description = "High capacity, no frontage. Buildings cannot connect directly.", Shortcut = "4"
            });
            Add(new BuildingDef
            {
                Id = "road_bridge", DisplayName = "Bridge", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 95, UpkeepPerDay = 5, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 4f, Rotatable = false, RequiredLevel = 2, XpReward = 15,
                PlaceOnWater = true, IconColor = Palette.Hex("9A9A94"),
                Description = "Carries a street over water. Your first river crossing is a milestone.", Shortcut = "5"
            });
            Add(new BuildingDef
            {
                Id = "path_foot", DisplayName = "Footpath", Category = BuildCategory.Roads,
                IsRoadTool = true, Cost = 3, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                MaxSlope = 2.4f, Rotatable = false, RequiredLevel = 1, XpReward = 1,
                IconColor = Palette.Hex("B0A890"),
                Description = "Pedestrians only. Cuts through parks and between blocks."
            });
        }

        // ---- Farming ---------------------------------------------------------------------

        private static void BuildFarming()
        {
            Add(new BuildingDef
            {
                Id = "farmhouse", DisplayName = "Farmhouse", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Farmhouse, SizeX = 2, SizeZ = 2,
                Cost = 220, UpkeepPerDay = 3, Residents = 4, Jobs = 6,
                PowerDemand = 2f, WaterDemand = 2f, SewageOutput = 1.5f,
                FoodStorage = 200f, RequiredLevel = 0, XpReward = 40,
                IconColor = Palette.Hex("C2A765"),
                Description = "Houses a farming family and manages the fields around it."
            });
            Add(new BuildingDef
            {
                Id = "barn", DisplayName = "Barn", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Barn, SizeX = 3, SizeZ = 2,
                Cost = 180, UpkeepPerDay = 2, Jobs = 4,
                FoodStorage = 500f, RequiredLevel = 0, XpReward = 30,
                IconColor = Palette.Hex("9E5240"),
                Description = "Stores harvested crops so they do not spoil in the field."
            });
            Add(new BuildingDef
            {
                Id = "granary", DisplayName = "Granary", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Silo, SizeX = 2, SizeZ = 2,
                Cost = 300, UpkeepPerDay = 4, Jobs = 3,
                FoodStorage = 1400f, PowerDemand = 2f, RequiredLevel = 2, XpReward = 45,
                IconColor = Palette.Hex("C7C2B0"),
                Description = "Bulk grain storage. Keeps the city fed through a bad winter."
            });
            Add(new BuildingDef
            {
                Id = "greenhouse", DisplayName = "Greenhouse", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Greenhouse, SizeX = 3, SizeZ = 2,
                Cost = 420, UpkeepPerDay = 7, Jobs = 5,
                PowerDemand = 6f, WaterDemand = 5f, FoodProducedPerDay = 8f,
                RequiredLevel = 4, XpReward = 60, IconColor = Palette.Hex("A8D4C2"),
                Description = "Grows tender crops out of season. Expensive, but frost-proof."
            });
            Add(new BuildingDef
            {
                Id = "windmill", DisplayName = "Windmill", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Windmill, SizeX = 2, SizeZ = 2,
                Cost = 340, UpkeepPerDay = 3, Jobs = 3,
                FoodProducedPerDay = 4f, LandValueBonus = 4f,
                RequiredLevel = 1, XpReward = 55, IconColor = Palette.Hex("E0D7C4"),
                Description = "Mills grain into flour. Also the prettiest thing on the skyline."
            });
            Add(new BuildingDef
            {
                Id = "well", DisplayName = "Farm well", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.PumpHouse, SizeX = 1, SizeZ = 1,
                Cost = 60, UpkeepPerDay = 1, WaterProduced = 6f, UtilityRadius = 9f,
                RequiresRoad = false, RequiredLevel = 0, XpReward = 15,
                IconColor = Palette.Hex("8FB5C2"),
                Description = "Draws groundwater for nearby fields and cottages."
            });
            Add(new BuildingDef
            {
                Id = "irrigation_pump", DisplayName = "Irrigation pump", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.PumpHouse, SizeX = 2, SizeZ = 1,
                Cost = 260, UpkeepPerDay = 5, Jobs = 2,
                PowerDemand = 4f, WaterProduced = 24f, UtilityRadius = 16f,
                RequiresWaterAdjacency = true, RequiredLevel = 2, XpReward = 50,
                IconColor = Palette.Hex("5CAFB8"),
                Description = "Lifts river water onto the fields. Must sit on a bank."
            });
            Add(new BuildingDef
            {
                Id = "stable", DisplayName = "Stable", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Barn, SizeX = 2, SizeZ = 2,
                Cost = 200, UpkeepPerDay = 3, Jobs = 3, FoodProducedPerDay = 3f,
                RequiredLevel = 1, XpReward = 30, IconColor = Palette.Hex("8B6A45"),
                Description = "Livestock shelter. Pasture nearby keeps the animals productive."
            });
            Add(new BuildingDef
            {
                Id = "market", DisplayName = "Farmers' market", Category = BuildCategory.Farming,
                Archetype = BuildingArchetype.Market, SizeX = 3, SizeZ = 3,
                Cost = 380, UpkeepPerDay = 6, Jobs = 12, LandValueBonus = 8f,
                Service = ServiceKind.Leisure, ServiceRadius = 14f, ServiceStrength = 0.6f,
                FoodStorage = 300f, RequiredLevel = 2, XpReward = 70,
                IconColor = Palette.Hex("E0A046"),
                Description = "Turns produce into money and gives the neighbourhood somewhere to go."
            });
        }

        // ---- Power -------------------------------------------------------------------------

        private static void BuildPower()
        {
            Add(new BuildingDef
            {
                Id = "power_coal", DisplayName = "Coal power station", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.PowerPlant, SizeX = 4, SizeZ = 4,
                Cost = 1200, UpkeepPerDay = 30, Jobs = 24,
                PowerProduced = 160f, WaterDemand = 12f, UtilityRadius = 26f,
                PollutionPerDay = 26f, NoisePerDay = 10f, LandValueBonus = -12f,
                RequiredLevel = 0, XpReward = 120, IconColor = Palette.Hex("6A6A72"),
                Description = "Cheap, filthy and dependable. Put it downwind of your housing."
            });
            Add(new BuildingDef
            {
                Id = "power_gas", DisplayName = "Gas turbine plant", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.PowerPlant, SizeX = 3, SizeZ = 3,
                Cost = 1600, UpkeepPerDay = 38, Jobs = 16,
                PowerProduced = 180f, WaterDemand = 8f, UtilityRadius = 26f,
                PollutionPerDay = 11f, NoisePerDay = 8f, LandValueBonus = -5f,
                RequiredLevel = 3, XpReward = 140, IconColor = Palette.Hex("A7ADB5"),
                Description = "Half the smoke of coal for a higher running cost."
            });
            Add(new BuildingDef
            {
                Id = "power_solar", DisplayName = "Solar array", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.SolarArray, SizeX = 4, SizeZ = 4,
                Cost = 1400, UpkeepPerDay = 10, Jobs = 4,
                PowerProduced = 70f, UtilityRadius = 20f,
                RequiredLevel = 5, XpReward = 150, IconColor = Palette.Hex("3A5A8C"),
                Description = "Silent and clean, but output drops at night and under heavy cloud."
            });
            Add(new BuildingDef
            {
                Id = "power_wind", DisplayName = "Wind turbine", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.WindTurbine, SizeX = 2, SizeZ = 2,
                Cost = 520, UpkeepPerDay = 6, Jobs = 1,
                PowerProduced = 26f, UtilityRadius = 14f, NoisePerDay = 3f,
                RequiredLevel = 4, XpReward = 80, IconColor = Palette.Hex("E8EEF4"),
                Description = "Needs open, exposed ground. Produces more in a storm."
            });
            Add(new BuildingDef
            {
                Id = "power_hydro", DisplayName = "Hydroelectric dam", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.HydroDam, SizeX = 4, SizeZ = 2,
                Cost = 2600, UpkeepPerDay = 24, Jobs = 18,
                PowerProduced = 220f, UtilityRadius = 30f, WaterProduced = 30f,
                RequiresWaterAdjacency = true, PlaceOnWater = true, RequiresFlat = false,
                RequiredLevel = 6, XpReward = 220, IconColor = Palette.Hex("8FB5C2"),
                Description = "Dams a river for power and water at once. Must span the channel."
            });
            Add(new BuildingDef
            {
                Id = "power_nuclear", DisplayName = "Nuclear plant", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.CoolingTower, SizeX = 5, SizeZ = 5,
                Cost = 6500, UpkeepPerDay = 90, Jobs = 60,
                PowerProduced = 640f, WaterDemand = 40f, UtilityRadius = 40f,
                PollutionPerDay = 4f, LandValueBonus = -18f,
                RequiredLevel = 9, XpReward = 400, IconColor = Palette.Hex("C2D4C7"),
                Description = "Vast output, vast cost, and a very unhappy neighbourhood."
            });
            Add(new BuildingDef
            {
                Id = "power_substation", DisplayName = "Substation", Category = BuildCategory.Power,
                Archetype = BuildingArchetype.PumpHouse, SizeX = 2, SizeZ = 2,
                Cost = 240, UpkeepPerDay = 4, PowerDemand = 0f, UtilityRadius = 24f,
                RequiredLevel = 1, XpReward = 35, IconColor = Palette.Hex("E0B33A"),
                Description = "Extends the grid. Chain these out to reach distant districts."
            });
        }

        // ---- Water and sewage ---------------------------------------------------------------

        private static void BuildWaterWorks()
        {
            Add(new BuildingDef
            {
                Id = "water_pump", DisplayName = "Water pumping station", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.PumpHouse, SizeX = 2, SizeZ = 2,
                Cost = 320, UpkeepPerDay = 6, Jobs = 4,
                PowerDemand = 5f, WaterProduced = 60f, UtilityRadius = 22f,
                RequiresWaterAdjacency = true, RequiredLevel = 0, XpReward = 60,
                IconColor = Palette.Hex("5CAFB8"),
                Description = "Takes raw water from a river or lake. Pollution upstream matters."
            });
            Add(new BuildingDef
            {
                Id = "water_tower", DisplayName = "Water tower", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.WaterTower, SizeX = 2, SizeZ = 2,
                Cost = 280, UpkeepPerDay = 4, PowerDemand = 1f,
                WaterProduced = 0f, UtilityRadius = 22f,
                RequiredLevel = 1, XpReward = 45, IconColor = Palette.Hex("B6B4AC"),
                Description = "Stores water and holds pressure. Keeps taps running during a spike."
            });
            Add(new BuildingDef
            {
                Id = "water_treatment", DisplayName = "Water treatment works", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.TreatmentWorks, SizeX = 4, SizeZ = 3,
                Cost = 900, UpkeepPerDay = 18, Jobs = 14,
                PowerDemand = 10f, WaterProduced = 120f, UtilityRadius = 28f,
                RequiresWaterAdjacency = true, RequiredLevel = 3, XpReward = 110,
                IconColor = Palette.Hex("7FC2D4"),
                Description = "Clean drinking water regardless of how dirty the river has become."
            });
            Add(new BuildingDef
            {
                Id = "sewage_outlet", DisplayName = "Sewage outfall", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.PumpHouse, SizeX = 2, SizeZ = 2,
                Cost = 180, UpkeepPerDay = 3, PowerDemand = 2f,
                SewageCapacity = 50f, UtilityRadius = 20f, PollutionPerDay = 14f,
                RequiresWaterAdjacency = true, RequiredLevel = 0, XpReward = 40,
                IconColor = Palette.Hex("7A6A4A"),
                Description = "Dumps waste straight into the water. Cheap now, costly later."
            });
            Add(new BuildingDef
            {
                Id = "sewage_treatment", DisplayName = "Sewage treatment plant", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.TreatmentWorks, SizeX = 4, SizeZ = 4,
                Cost = 1100, UpkeepPerDay = 22, Jobs = 16,
                PowerDemand = 14f, SewageCapacity = 220f, UtilityRadius = 30f,
                PollutionPerDay = 3f, NoisePerDay = 4f, LandValueBonus = -8f,
                RequiredLevel = 4, XpReward = 150, IconColor = Palette.Hex("8C9E7A"),
                Description = "Processes waste properly. Your rivers will thank you."
            });
            Add(new BuildingDef
            {
                Id = "recycling", DisplayName = "Recycling centre", Category = BuildCategory.WaterWorks,
                Archetype = BuildingArchetype.Warehouse, SizeX = 3, SizeZ = 3,
                Cost = 760, UpkeepPerDay = 14, Jobs = 20,
                PowerDemand = 8f, PollutionPerDay = -8f,
                RequiredLevel = 6, XpReward = 120, IconColor = Palette.Hex("5BC27A"),
                Description = "Actively reduces pollution across the district."
            });
        }

        // ---- Emergency and health -------------------------------------------------------------

        private static void BuildServices()
        {
            Add(new BuildingDef
            {
                Id = "police_post", DisplayName = "Police post", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.PoliceStation, SizeX = 2, SizeZ = 2,
                Cost = 360, UpkeepPerDay = 12, Jobs = 8,
                PowerDemand = 3f, WaterDemand = 2f, SewageOutput = 1.5f,
                Service = ServiceKind.Police, ServiceRadius = 16f, ServiceStrength = 0.7f,
                RequiredLevel = 1, XpReward = 60, IconColor = Palette.Hex("4F7FD4"),
                Description = "Keeps crime down on the streets around it."
            });
            Add(new BuildingDef
            {
                Id = "police_station", DisplayName = "Police station", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.PoliceStation, SizeX = 3, SizeZ = 3,
                Cost = 980, UpkeepPerDay = 28, Jobs = 26,
                PowerDemand = 7f, WaterDemand = 5f, SewageOutput = 4f,
                Service = ServiceKind.Police, ServiceRadius = 30f, ServiceStrength = 1.2f,
                RequiredLevel = 4, XpReward = 140, IconColor = Palette.Hex("2F6FB5"),
                Description = "District-wide coverage with patrol cars that actually drive around."
            });
            Add(new BuildingDef
            {
                Id = "fire_post", DisplayName = "Fire post", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.FireStation, SizeX = 2, SizeZ = 2,
                Cost = 380, UpkeepPerDay = 12, Jobs = 8,
                PowerDemand = 3f, WaterDemand = 6f, SewageOutput = 2f,
                Service = ServiceKind.Fire, ServiceRadius = 16f, ServiceStrength = 0.7f,
                RequiredLevel = 1, XpReward = 60, IconColor = Palette.Hex("E05A4A"),
                Description = "A single engine and crew. Fires outside its reach burn."
            });
            Add(new BuildingDef
            {
                Id = "fire_station", DisplayName = "Fire station", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.FireStation, SizeX = 3, SizeZ = 3,
                Cost = 1020, UpkeepPerDay = 30, Jobs = 24,
                PowerDemand = 7f, WaterDemand = 14f, SewageOutput = 5f,
                Service = ServiceKind.Fire, ServiceRadius = 30f, ServiceStrength = 1.3f,
                RequiredLevel = 4, XpReward = 150, IconColor = Palette.Hex("C23B3B"),
                Description = "Full appliance hall. Industry needs this nearby or it will burn."
            });
            Add(new BuildingDef
            {
                Id = "clinic", DisplayName = "Clinic", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.Hospital, SizeX = 2, SizeZ = 2,
                Cost = 420, UpkeepPerDay = 14, Jobs = 10,
                PowerDemand = 4f, WaterDemand = 5f, SewageOutput = 4f,
                Service = ServiceKind.Health, ServiceRadius = 15f, ServiceStrength = 0.6f,
                RequiredLevel = 2, XpReward = 70, IconColor = Palette.Hex("5BC2A8"),
                Description = "Day-to-day care. Enough for a village, not for a city."
            });
            Add(new BuildingDef
            {
                Id = "hospital", DisplayName = "Hospital", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.Hospital, SizeX = 4, SizeZ = 4,
                Cost = 2200, UpkeepPerDay = 60, Jobs = 80,
                PowerDemand = 20f, WaterDemand = 24f, SewageOutput = 20f,
                Service = ServiceKind.Health, ServiceRadius = 34f, ServiceStrength = 1.5f,
                LandValueBonus = 6f, RequiredLevel = 5, XpReward = 250,
                IconColor = Palette.Hex("3FA896"),
                Description = "Serious medicine. Raises happiness and life expectancy citywide."
            });
            Add(new BuildingDef
            {
                Id = "cemetery", DisplayName = "Cemetery", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.Cemetery, SizeX = 3, SizeZ = 3,
                Cost = 300, UpkeepPerDay = 5, Jobs = 3,
                Service = ServiceKind.Faith, ServiceRadius = 12f, ServiceStrength = 0.4f,
                RequiredLevel = 3, XpReward = 50, IconColor = Palette.Hex("9AA7B4"),
                Description = "Every city needs one eventually."
            });
            Add(new BuildingDef
            {
                Id = "church", DisplayName = "Church", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.Church, SizeX = 3, SizeZ = 3,
                Cost = 640, UpkeepPerDay = 8, Jobs = 4,
                PowerDemand = 2f, WaterDemand = 2f,
                Service = ServiceKind.Faith, ServiceRadius = 20f, ServiceStrength = 0.8f,
                LandValueBonus = 7f, RequiredLevel = 2, XpReward = 100,
                IconColor = Palette.Hex("D8CFB8"),
                Description = "A spire to build the old town around."
            });
            Add(new BuildingDef
            {
                Id = "town_hall", DisplayName = "Town hall", Category = BuildCategory.Services,
                Archetype = BuildingArchetype.CivicHall, SizeX = 4, SizeZ = 3,
                Cost = 1500, UpkeepPerDay = 24, Jobs = 30,
                PowerDemand = 10f, WaterDemand = 8f, SewageOutput = 6f,
                LandValueBonus = 14f, RequiredLevel = 3, XpReward = 300,
                IconColor = Palette.Hex("E0D7C4"),
                Description = "The seat of the city. Unlocks the budget and taxation panels."
            });
        }

        // ---- Education -----------------------------------------------------------------------

        private static void BuildEducation()
        {
            Add(new BuildingDef
            {
                Id = "school_primary", DisplayName = "Primary school", Category = BuildCategory.Education,
                Archetype = BuildingArchetype.SchoolBlock, SizeX = 3, SizeZ = 3,
                Cost = 680, UpkeepPerDay = 20, Jobs = 18,
                PowerDemand = 6f, WaterDemand = 8f, SewageOutput = 6f,
                Service = ServiceKind.Education, ServiceRadius = 20f, ServiceStrength = 1f,
                LandValueBonus = 5f, RequiredLevel = 1, XpReward = 110,
                IconColor = Palette.Hex("E0A046"),
                Description = "Children must be able to walk here. Watch the catchment overlay."
            });
            Add(new BuildingDef
            {
                Id = "school_high", DisplayName = "High school", Category = BuildCategory.Education,
                Archetype = BuildingArchetype.SchoolBlock, SizeX = 4, SizeZ = 3,
                Cost = 1250, UpkeepPerDay = 34, Jobs = 32,
                PowerDemand = 11f, WaterDemand = 13f, SewageOutput = 11f,
                Service = ServiceKind.Education, ServiceRadius = 28f, ServiceStrength = 1.3f,
                LandValueBonus = 7f, RequiredLevel = 4, XpReward = 180,
                IconColor = Palette.Hex("D48C2E"),
                Description = "Educated residents take the office jobs and pay more tax."
            });
            Add(new BuildingDef
            {
                Id = "library", DisplayName = "Library", Category = BuildCategory.Education,
                Archetype = BuildingArchetype.CivicHall, SizeX = 3, SizeZ = 2,
                Cost = 540, UpkeepPerDay = 12, Jobs = 8,
                PowerDemand = 4f, WaterDemand = 2f,
                Service = ServiceKind.Education, ServiceRadius = 22f, ServiceStrength = 0.6f,
                LandValueBonus = 6f, RequiredLevel = 3, XpReward = 90,
                IconColor = Palette.Hex("B58C5A"),
                Description = "Cheap education coverage and a happiness bump."
            });
            Add(new BuildingDef
            {
                Id = "university", DisplayName = "University", Category = BuildCategory.Education,
                Archetype = BuildingArchetype.CivicHall, SizeX = 5, SizeZ = 4,
                Cost = 3200, UpkeepPerDay = 70, Jobs = 90,
                PowerDemand = 24f, WaterDemand = 22f, SewageOutput = 18f,
                Service = ServiceKind.Education, ServiceRadius = 40f, ServiceStrength = 1.8f,
                LandValueBonus = 16f, RequiredLevel = 7, XpReward = 400,
                IconColor = Palette.Hex("9E7A4A"),
                Description = "Unlocks the high-tech industries and the tallest office towers."
            });
        }

        // ---- Leisure --------------------------------------------------------------------------

        private static void BuildLeisure()
        {
            Add(new BuildingDef
            {
                Id = "park_small", DisplayName = "Pocket park", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Park, SizeX = 2, SizeZ = 2,
                Cost = 90, UpkeepPerDay = 2, RequiresRoad = false,
                Service = ServiceKind.Leisure, ServiceRadius = 9f, ServiceStrength = 0.5f,
                LandValueBonus = 6f, PollutionPerDay = -2f,
                RequiredLevel = 0, XpReward = 25, IconColor = Palette.Hex("8FD46A"),
                Description = "Trees, a bench, and happier neighbours."
            });
            Add(new BuildingDef
            {
                Id = "plaza", DisplayName = "Plaza", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Plaza, SizeX = 3, SizeZ = 3,
                Cost = 220, UpkeepPerDay = 4, RequiresRoad = false,
                Service = ServiceKind.Leisure, ServiceRadius = 13f, ServiceStrength = 0.7f,
                LandValueBonus = 9f, RequiredLevel = 2, XpReward = 50,
                IconColor = Palette.Hex("C7C2B0"),
                Description = "Paving, a fountain and somewhere for the market crowd to spill into."
            });
            Add(new BuildingDef
            {
                Id = "playground", DisplayName = "Playground", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Playground, SizeX = 2, SizeZ = 2,
                Cost = 140, UpkeepPerDay = 3, RequiresRoad = false,
                Service = ServiceKind.Leisure, ServiceRadius = 10f, ServiceStrength = 0.6f,
                LandValueBonus = 5f, RequiredLevel = 1, XpReward = 35,
                IconColor = Palette.Hex("E8B23A"),
                Description = "Families with children will not settle far from one."
            });
            Add(new BuildingDef
            {
                Id = "sports_field", DisplayName = "Sports field", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Park, SizeX = 4, SizeZ = 3,
                Cost = 320, UpkeepPerDay = 7, Jobs = 4, WaterDemand = 4f,
                Service = ServiceKind.Leisure, ServiceRadius = 16f, ServiceStrength = 0.9f,
                LandValueBonus = 7f, RequiredLevel = 3, XpReward = 70,
                IconColor = Palette.Hex("6FA83F"),
                Description = "Pitches and courts. Keeps a growing population content."
            });
            Add(new BuildingDef
            {
                Id = "stadium", DisplayName = "Stadium", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Stadium, SizeX = 6, SizeZ = 5,
                Cost = 4200, UpkeepPerDay = 80, Jobs = 70,
                PowerDemand = 30f, WaterDemand = 20f, SewageOutput = 18f,
                Service = ServiceKind.Leisure, ServiceRadius = 44f, ServiceStrength = 2f,
                NoisePerDay = 14f, LandValueBonus = 10f,
                RequiredLevel = 8, XpReward = 450, IconColor = Palette.Hex("46B0E0"),
                Description = "A landmark that lifts the whole city - and jams every road near it."
            });
            Add(new BuildingDef
            {
                Id = "monument", DisplayName = "Monument", Category = BuildCategory.Leisure,
                Archetype = BuildingArchetype.Monument, SizeX = 2, SizeZ = 2,
                Cost = 1800, UpkeepPerDay = 10, RequiresRoad = false,
                Service = ServiceKind.Leisure, ServiceRadius = 26f, ServiceStrength = 1f,
                LandValueBonus = 22f, RequiredLevel = 6, XpReward = 300,
                IconColor = Palette.Hex("E0C54A"),
                Description = "Pure prestige. Built when a city has nothing left to prove."
            });
        }

        // ---- Transport ---------------------------------------------------------------------------

        private static void BuildTransport()
        {
            Add(new BuildingDef
            {
                Id = "bus_depot", DisplayName = "Bus depot", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.BusDepot, SizeX = 3, SizeZ = 3,
                Cost = 620, UpkeepPerDay = 16, Jobs = 18,
                PowerDemand = 5f, WaterDemand = 4f, SewageOutput = 3f,
                Service = ServiceKind.Transit, ServiceRadius = 26f, ServiceStrength = 1f,
                NoisePerDay = 5f, RequiredLevel = 3, XpReward = 120,
                IconColor = Palette.Hex("E0A046"),
                Description = "Takes cars off the street. Traffic drops wherever it reaches."
            });
            Add(new BuildingDef
            {
                Id = "dock", DisplayName = "Dock", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Dock, SizeX = 4, SizeZ = 3,
                Cost = 880, UpkeepPerDay = 18, Jobs = 26,
                PowerDemand = 6f, PollutionPerDay = 6f, FoodStorage = 400f,
                RequiresWaterAdjacency = true, RequiresFlat = false,
                RequiredLevel = 4, XpReward = 180, IconColor = Palette.Hex("5A6B7A"),
                Description = "Moves goods by water and lands fishing boats."
            });
            Add(new BuildingDef
            {
                Id = "lighthouse", DisplayName = "Lighthouse", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Lighthouse, SizeX = 2, SizeZ = 2,
                Cost = 520, UpkeepPerDay = 6, Jobs = 2,
                PowerDemand = 2f, LandValueBonus = 8f,
                RequiresWaterAdjacency = true, RequiresRoad = false,
                RequiredLevel = 5, XpReward = 140, IconColor = Palette.Hex("E05A4A"),
                Description = "Guides boats in at night. Mostly, it just looks right on a headland."
            });
            Add(new BuildingDef
            {
                Id = "runway", DisplayName = "Runway", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Plaza, SizeX = 12, SizeZ = 3,
                Cost = 1800, UpkeepPerDay = 20, RequiresRoad = false,
                NoisePerDay = 20f, LandValueBonus = -10f, MaxSlope = 0.6f,
                RequiredLevel = 6, XpReward = 220, IconColor = Palette.Hex("44484E"),
                Description = "Long, flat and loud. Aircraft need one before they will land."
            });
            Add(new BuildingDef
            {
                Id = "airport_terminal", DisplayName = "Airport terminal", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Terminal, SizeX = 6, SizeZ = 4,
                Cost = 3400, UpkeepPerDay = 70, Jobs = 90,
                PowerDemand = 28f, WaterDemand = 22f, SewageOutput = 18f,
                Service = ServiceKind.Transit, ServiceRadius = 30f, ServiceStrength = 1.2f,
                NoisePerDay = 12f, RequiredLevel = 7, XpReward = 420,
                IconColor = Palette.Hex("7FA9C4"),
                Description = "Connects the city to the world. Needs a runway and a lot of road."
            });
            Add(new BuildingDef
            {
                Id = "hangar", DisplayName = "Hangar", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Hangar, SizeX = 4, SizeZ = 4,
                Cost = 900, UpkeepPerDay = 14, Jobs = 16,
                PowerDemand = 6f, NoisePerDay = 6f,
                RequiredLevel = 6, XpReward = 160, IconColor = Palette.Hex("A7ADB5"),
                Description = "Maintenance and parking for aircraft between flights."
            });
            Add(new BuildingDef
            {
                Id = "control_tower", DisplayName = "Control tower", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.ControlTower, SizeX = 2, SizeZ = 2,
                Cost = 1200, UpkeepPerDay = 22, Jobs = 14,
                PowerDemand = 9f, RequiredLevel = 7, XpReward = 200,
                IconColor = Palette.Hex("46B0E0"),
                Description = "Doubles how many aircraft the airport can handle at once."
            });
            Add(new BuildingDef
            {
                Id = "car_park", DisplayName = "Car park", Category = BuildCategory.Transport,
                Archetype = BuildingArchetype.Plaza, SizeX = 3, SizeZ = 3,
                Cost = 180, UpkeepPerDay = 2,
                LandValueBonus = -3f, RequiredLevel = 2, XpReward = 20,
                IconColor = Palette.Hex("4A4D52"),
                Description = "Shops want one nearby or customers stay home."
            });
        }

        // ---- Industry ------------------------------------------------------------------------------

        private static void BuildIndustry()
        {
            Add(new BuildingDef
            {
                Id = "workshop", DisplayName = "Workshop", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Factory, SizeX = 2, SizeZ = 2,
                Cost = 240, UpkeepPerDay = 5, Jobs = 10,
                PowerDemand = 4f, WaterDemand = 2f, SewageOutput = 2f,
                PollutionPerDay = 4f, NoisePerDay = 3f,
                RequiredLevel = 0, XpReward = 40, IconColor = Palette.Hex("8B6A45"),
                Description = "Small-scale making and mending. The first industry a town gets."
            });
            Add(new BuildingDef
            {
                Id = "lumber_mill", DisplayName = "Lumber mill", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Warehouse, SizeX = 3, SizeZ = 3,
                Cost = 480, UpkeepPerDay = 9, Jobs = 18,
                PowerDemand = 7f, WaterDemand = 3f,
                PollutionPerDay = 6f, NoisePerDay = 7f,
                RequiredLevel = 1, XpReward = 80, IconColor = Palette.Hex("8C6239"),
                Description = "Works best with forest nearby - it will clear the trees as it runs."
            });
            Add(new BuildingDef
            {
                Id = "quarry", DisplayName = "Quarry", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Warehouse, SizeX = 4, SizeZ = 4,
                Cost = 560, UpkeepPerDay = 11, Jobs = 22,
                PowerDemand = 9f, WaterDemand = 4f,
                PollutionPerDay = 12f, NoisePerDay = 14f, LandValueBonus = -10f,
                RequiresFlat = false, MaxSlope = 3f,
                RequiredLevel = 2, XpReward = 90, IconColor = Palette.Hex("8A8A93"),
                Description = "Cuts stone out of the hillside. Noisy, dusty, necessary."
            });
            Add(new BuildingDef
            {
                Id = "factory", DisplayName = "Factory", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Factory, SizeX = 4, SizeZ = 3,
                Cost = 980, UpkeepPerDay = 20, Jobs = 48,
                PowerDemand = 18f, WaterDemand = 10f, SewageOutput = 8f,
                PollutionPerDay = 18f, NoisePerDay = 10f, LandValueBonus = -8f,
                RequiredLevel = 3, XpReward = 150, IconColor = Palette.Hex("8A5A3C"),
                Description = "Serious employment and serious smoke. Zone housing well away."
            });
            Add(new BuildingDef
            {
                Id = "warehouse", DisplayName = "Warehouse", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Warehouse, SizeX = 4, SizeZ = 3,
                Cost = 420, UpkeepPerDay = 7, Jobs = 14,
                PowerDemand = 5f, FoodStorage = 600f,
                NoisePerDay = 4f, RequiredLevel = 2, XpReward = 70,
                IconColor = Palette.Hex("B6B4AC"),
                Description = "Storage for goods and food. Keeps shops stocked."
            });
            Add(new BuildingDef
            {
                Id = "refinery", DisplayName = "Refinery", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.Factory, SizeX = 5, SizeZ = 4,
                Cost = 2400, UpkeepPerDay = 46, Jobs = 70,
                PowerDemand = 34f, WaterDemand = 26f, SewageOutput = 20f,
                PollutionPerDay = 38f, NoisePerDay = 14f, LandValueBonus = -20f,
                RequiredLevel = 6, XpReward = 280, IconColor = Palette.Hex("6A6A72"),
                Description = "The dirtiest thing you can build. Also the most profitable."
            });
            Add(new BuildingDef
            {
                Id = "tech_park", DisplayName = "Technology park", Category = BuildCategory.Industry,
                Archetype = BuildingArchetype.OfficeBlock, SizeX = 4, SizeZ = 4,
                Cost = 2800, UpkeepPerDay = 40, Jobs = 80,
                PowerDemand = 22f, WaterDemand = 10f, SewageOutput = 8f,
                LandValueBonus = 12f, RequiredLevel = 8, XpReward = 320,
                IconColor = Palette.Hex("7A8CD4"),
                Description = "Clean industry for an educated workforce. Needs a university."
            });
        }

        // ---- Buildings the simulation grows inside zones -----------------------------------------------

        /// <summary>
        /// The player paints a zone; these are what actually appear in it. Each zone has a
        /// ladder of density tiers, and a tier only shows up once demand and land value support
        /// it - which is why a well-served city centre grows upwards on its own.
        /// </summary>
        private static void BuildGrowables()
        {
            // Residential ----------------------------------------------------------------
            AddGrowable("grow_res_cottage", "Cottage", BuildingArchetype.Cottage, ZoneType.ResidentialLow, 0,
                2, 2, 1, residents: 4, jobs: 0, cost: 70, landValue: 0f);
            AddGrowable("grow_res_house", "House", BuildingArchetype.House, ZoneType.ResidentialLow, 1,
                2, 2, 2, residents: 6, jobs: 0, cost: 120, landValue: 0.25f);
            AddGrowable("grow_res_terrace", "Terrace", BuildingArchetype.Townhouse, ZoneType.ResidentialMedium, 0,
                3, 2, 3, residents: 18, jobs: 2, cost: 260, landValue: 0.2f);
            AddGrowable("grow_res_block", "Apartment block", BuildingArchetype.ApartmentBlock, ZoneType.ResidentialMedium, 1,
                3, 3, 5, residents: 48, jobs: 4, cost: 560, landValue: 0.45f);
            AddGrowable("grow_res_tower", "Residential tower", BuildingArchetype.Tower, ZoneType.ResidentialHigh, 0,
                3, 3, 12, residents: 160, jobs: 10, cost: 1600, landValue: 0.6f);
            AddGrowable("grow_res_highrise", "High-rise", BuildingArchetype.Tower, ZoneType.ResidentialHigh, 1,
                4, 4, 20, residents: 320, jobs: 18, cost: 3200, landValue: 0.78f);

            // Commercial -----------------------------------------------------------------
            AddGrowable("grow_com_shop", "Corner shop", BuildingArchetype.Shop, ZoneType.CommercialLow, 0,
                2, 2, 1, residents: 0, jobs: 6, cost: 110, landValue: 0f);
            AddGrowable("grow_com_parade", "Shopping parade", BuildingArchetype.Shop, ZoneType.CommercialLow, 1,
                3, 2, 2, residents: 4, jobs: 16, cost: 280, landValue: 0.3f);
            AddGrowable("grow_com_store", "Department store", BuildingArchetype.BigBox, ZoneType.CommercialHigh, 0,
                4, 3, 2, residents: 0, jobs: 44, cost: 760, landValue: 0.42f);
            AddGrowable("grow_com_mall", "Shopping centre", BuildingArchetype.BigBox, ZoneType.CommercialHigh, 1,
                5, 4, 3, residents: 0, jobs: 96, cost: 1800, landValue: 0.6f);

            // Offices --------------------------------------------------------------------
            AddGrowable("grow_off_low", "Office building", BuildingArchetype.OfficeBlock, ZoneType.Office, 0,
                3, 3, 5, residents: 0, jobs: 60, cost: 900, landValue: 0.4f);
            AddGrowable("grow_off_tower", "Office tower", BuildingArchetype.Tower, ZoneType.Office, 1,
                4, 4, 16, residents: 0, jobs: 220, cost: 3400, landValue: 0.72f);

            // Industry -------------------------------------------------------------------
            AddGrowable("grow_ind_workshop", "Workshop", BuildingArchetype.Factory, ZoneType.Industrial, 0,
                2, 2, 1, residents: 0, jobs: 12, cost: 150, landValue: 0f, pollution: 4f);
            AddGrowable("grow_ind_works", "Works", BuildingArchetype.Warehouse, ZoneType.Industrial, 1,
                3, 3, 1, residents: 0, jobs: 30, cost: 420, landValue: 0.15f, pollution: 9f);
            AddGrowable("grow_ind_plant", "Industrial plant", BuildingArchetype.Factory, ZoneType.Industrial, 2,
                4, 4, 2, residents: 0, jobs: 70, cost: 1100, landValue: 0.3f, pollution: 18f);
        }

        private static void AddGrowable(string id, string name, BuildingArchetype archetype, ZoneType zone,
            int tier, int sizeX, int sizeZ, int floors, int residents, int jobs, int cost, float landValue,
            float pollution = 0f)
        {
            // Service demand scales with how many people use the building.
            float people = residents + jobs;

            Add(new BuildingDef
            {
                Id = id,
                DisplayName = name,
                Category = BuildCategory.Zoning,
                Archetype = archetype,
                IsGrowable = true,
                GrowsIn = zone,
                DensityTier = tier,
                MinLandValue = landValue,
                SizeX = sizeX,
                SizeZ = sizeZ,
                Floors = floors,
                Cost = cost,
                UpkeepPerDay = Mathf.Max(1, cost / 120),
                Residents = residents,
                Jobs = jobs,
                PowerDemand = people * 0.075f + 0.4f,
                WaterDemand = people * 0.06f + 0.3f,
                SewageOutput = people * 0.05f + 0.2f,
                PollutionPerDay = pollution,
                NoisePerDay = pollution * 0.4f + (jobs > 40 ? 3f : 0f),
                LandValueBonus = zone == ZoneType.Industrial ? -pollution * 0.4f : 0f,
                RequiresRoad = true,
                MaxSlope = 1.4f,
                XpReward = 4 + tier * 6,
                IconColor = Palette.UiAccent,
                Description = name
            });
        }

        /// <summary>Density ladder for a zone, lowest tier first.</summary>
        public static List<BuildingDef> GrowablesFor(ZoneType zone)
        {
            EnsureBuilt();
            var result = new List<BuildingDef>();
            for (int i = 0; i < _all.Count; i++)
                if (_all[i].IsGrowable && _all[i].GrowsIn == zone) result.Add(_all[i]);
            result.Sort((a, b) => a.DensityTier.CompareTo(b.DensityTier));
            return result;
        }

        // ---- Terraform and demolish ----------------------------------------------------------------

        private static void BuildTools()
        {
            Add(new BuildingDef
            {
                Id = "terrain_raise", DisplayName = "Raise ground", Category = BuildCategory.Terraform,
                Cost = 12, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                Rotatable = false, RequiredLevel = 2, XpReward = 0,
                IconColor = Palette.Hex("8A7352"), Description = "Build up the land under the cursor."
            });
            Add(new BuildingDef
            {
                Id = "terrain_lower", DisplayName = "Lower ground", Category = BuildCategory.Terraform,
                Cost = 12, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                Rotatable = false, RequiredLevel = 2, XpReward = 0,
                IconColor = Palette.Hex("6B4F3A"), Description = "Dig the land down. Below sea level it floods."
            });
            Add(new BuildingDef
            {
                Id = "terrain_level", DisplayName = "Level ground", Category = BuildCategory.Terraform,
                Cost = 18, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                Rotatable = false, RequiredLevel = 2, XpReward = 0,
                IconColor = Palette.Hex("B6B4AC"), Description = "Flatten an area to one height, ready to build on."
            });
            Add(new BuildingDef
            {
                Id = "plant_trees", DisplayName = "Plant trees", Category = BuildCategory.Terraform,
                Cost = 8, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                Rotatable = false, RequiredLevel = 1, XpReward = 1,
                IconColor = Palette.Hex("3F7F2E"), Description = "Replant woodland. Soaks up pollution over time."
            });
            Add(new BuildingDef
            {
                Id = "demolish", DisplayName = "Demolish", Category = BuildCategory.Demolish,
                Cost = 0, UpkeepPerDay = 0, RequiresRoad = false, RequiresFlat = false,
                Rotatable = false, RequiredLevel = 0, XpReward = 0,
                IconColor = Palette.Hex("E05A4A"), Shortcut = "X",
                Description = "Clear buildings, roads and zoning. Refunds a fraction of the cost."
            });
        }
    }
}
