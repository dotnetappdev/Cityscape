using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Buildings
{
    /// <summary>Top-level grouping. Drives the toolbar and the radial picker's outer ring.</summary>
    public enum BuildCategory
    {
        Zoning = 0,
        Roads,
        Farming,
        Power,
        WaterWorks,
        Services,
        Education,
        Leisure,
        Transport,
        Industry,
        Terraform,
        Demolish
    }

    /// <summary>Which mesh recipe builds this thing. Many definitions share one archetype.</summary>
    public enum BuildingArchetype
    {
        Cottage = 0,
        House,
        Townhouse,
        ApartmentBlock,
        Tower,
        Shop,
        BigBox,
        OfficeBlock,
        Warehouse,
        Factory,
        Barn,
        Farmhouse,
        Silo,
        Greenhouse,
        Windmill,
        WaterTower,
        PumpHouse,
        TreatmentWorks,
        PowerPlant,
        CoolingTower,
        SolarArray,
        WindTurbine,
        HydroDam,
        CivicHall,
        Church,
        SchoolBlock,
        Hospital,
        PoliceStation,
        FireStation,
        Stadium,
        Terminal,
        Hangar,
        ControlTower,
        Dock,
        Park,
        Plaza,
        Playground,
        Cemetery,
        Monument,
        Lighthouse,
        BusDepot,
        Market
    }

    /// <summary>Services that radiate coverage over nearby tiles.</summary>
    public enum ServiceKind
    {
        None = 0,
        Police,
        Fire,
        Health,
        Education,
        Leisure,
        Transit,
        Faith
    }

    /// <summary>
    /// Static definition of one placeable thing. All balance numbers live here so the
    /// simulation stays generic and the game can be tuned in one file.
    /// </summary>
    public sealed class BuildingDef
    {
        public string Id;
        public string DisplayName;
        public BuildCategory Category;
        public BuildingArchetype Archetype;

        public int SizeX = 1;
        public int SizeZ = 1;

        public int Cost = 100;
        public int UpkeepPerDay = 2;

        /// <summary>Storeys, where the archetype supports it.</summary>
        public int Floors = 1;

        // ---- Utilities. Production is what the building adds to the network, demand what it takes.
        public float PowerProduced;
        public float PowerDemand;
        public float WaterProduced;
        public float WaterDemand;
        public float SewageCapacity;
        public float SewageOutput;

        /// <summary>Tiles the utility reaches along the road/pipe network.</summary>
        public float UtilityRadius = 0f;

        // ---- People
        public int Residents;
        public int Jobs;

        // ---- Services
        public ServiceKind Service = ServiceKind.None;
        public float ServiceRadius = 0f;
        public float ServiceStrength = 1f;

        // ---- Nuisance and appeal
        public float PollutionPerDay;
        public float NoisePerDay;
        public float LandValueBonus;

        // ---- Food
        public float FoodStorage;
        public float FoodProducedPerDay;

        // ---- Placement rules
        public bool RequiresRoad = true;
        public bool RequiresWaterAdjacency;
        public bool PlaceOnWater;
        public bool RequiresFlat = true;
        public float MaxSlope = 1.2f;
        public bool Rotatable = true;
        public bool IsZoneTool;
        public bool IsRoadTool;

        /// <summary>
        /// Grown by the simulation when demand allows, rather than placed by the player. These
        /// never appear in the toolbar or the radial picker.
        /// </summary>
        public bool IsGrowable;

        /// <summary>Which zone this grows in, when <see cref="IsGrowable"/> is set.</summary>
        public World.ZoneType GrowsIn = World.ZoneType.None;

        /// <summary>0 = lowest density of its zone, higher tiers need more demand and land value.</summary>
        public int DensityTier;

        /// <summary>Minimum land value (0-1) before this tier will appear.</summary>
        public float MinLandValue;

        // ---- Progression
        public int RequiredLevel;
        public int XpReward = 10;

        public string Description = "";

        /// <summary>Accent colour used by the picker icon and the minimap blip.</summary>
        public Color IconColor = Palette.UiAccent;

        /// <summary>Keyboard shortcut shown in the UI and announced by the screen reader.</summary>
        public string Shortcut = "";

        public int FootprintArea { get { return SizeX * SizeZ; } }
    }
}
