using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Farming
{
    public enum CropType
    {
        Fallow = 0,
        Wheat,
        Barley,
        Rye,
        Oats,
        Corn,
        Onion,
        Potato,
        Carrot,
        Turnip,
        Beetroot,
        Cabbage,
        Lettuce,
        Tomato,
        Pumpkin,
        Strawberry,
        Sunflower,
        Soybean,
        Flax,
        Hops,
        Rice,
        Grapes,
        Apples,
        Pasture
    }

    /// <summary>How a crop is drawn, which also decides how it behaves in the field.</summary>
    public enum CropForm
    {
        Grain,      // dense stalks with a seed head
        Root,       // bulb or crown sitting in a ridge of soil
        Leafy,      // tight heads of leaves
        Vine,       // staked rows with fruit
        Tall,       // corn, sunflowers
        Orchard,    // trees in rows
        Paddy,      // flooded field
        Trellis,    // hops, grapes
        Grass       // pasture for animals
    }

    public enum Season
    {
        Spring = 0,
        Summer = 1,
        Autumn = 2,
        Winter = 3
    }

    /// <summary>Static definition of a crop. Balance lives here, not scattered through the sim.</summary>
    public sealed class CropDef
    {
        public CropType Type;
        public string DisplayName;
        public CropForm Form;

        /// <summary>In-game days from sowing to harvest at ideal fertility.</summary>
        public float GrowthDays = 60f;

        /// <summary>Food units produced per tile at full fertility and health.</summary>
        public float YieldPerTile = 10f;

        /// <summary>Cost in credits to sow one tile.</summary>
        public int SeedCost = 6;

        /// <summary>Market value per unit of produce.</summary>
        public float UnitPrice = 1.0f;

        /// <summary>Water demand per tile per day. Paddy rice is thirsty, rye is not.</summary>
        public float WaterDemand = 1.0f;

        /// <summary>Minimum soil fertility (0-1) below which the crop will not thrive.</summary>
        public float MinFertility = 0.2f;

        /// <summary>Seasons the crop can be sown in.</summary>
        public Season[] SowSeasons = { Season.Spring };

        /// <summary>Dies if left in the ground through a frost.</summary>
        public bool FrostTender = true;

        /// <summary>Harvested without replanting (pasture, orchards, vines).</summary>
        public bool Perennial;

        /// <summary>Main colour of the mature plant, used by the mesh factory and the UI icon.</summary>
        public Color PlantColor = Palette.Hex("6E9B45");

        /// <summary>Colour of the edible part, for ripe fruit, bulbs and seed heads.</summary>
        public Color ProduceColor = Palette.Hex("D8C25A");

        /// <summary>Player level required before this crop can be sown.</summary>
        public int RequiredLevel;

        /// <summary>One line shown in the picker.</summary>
        public string Blurb = "";

        public int PlantsPerTile = 14;
        public float MatureHeight = 0.6f;
    }

    /// <summary>
    /// Every crop in the game. The spread of growth times, water needs and sowing seasons is
    /// what makes crop rotation worth doing rather than planting wheat everywhere.
    /// </summary>
    public static class CropDatabase
    {
        private static Dictionary<CropType, CropDef> _byType;
        private static List<CropDef> _all;

        public static IReadOnlyList<CropDef> All
        {
            get { EnsureBuilt(); return _all; }
        }

        public static CropDef Get(CropType type)
        {
            EnsureBuilt();
            CropDef def;
            return _byType.TryGetValue(type, out def) ? def : _byType[CropType.Wheat];
        }

        public static bool CanSow(CropType type, Season season)
        {
            CropDef def = Get(type);
            for (int i = 0; i < def.SowSeasons.Length; i++)
                if (def.SowSeasons[i] == season) return true;
            return false;
        }

        private static void EnsureBuilt()
        {
            if (_byType != null) return;

            _all = new List<CropDef>();
            _byType = new Dictionary<CropType, CropDef>();

            Add(new CropDef
            {
                Type = CropType.Wheat, DisplayName = "Wheat", Form = CropForm.Grain,
                GrowthDays = 70f, YieldPerTile = 12f, SeedCost = 5, UnitPrice = 1.0f,
                WaterDemand = 0.9f, MinFertility = 0.25f,
                SowSeasons = new[] { Season.Spring, Season.Autumn }, FrostTender = false,
                PlantColor = Palette.Hex("A8A045"), ProduceColor = Palette.Hex("E0C765"),
                PlantsPerTile = 26, MatureHeight = 0.72f,
                Blurb = "The backbone of any city's bread supply. Hardy and forgiving."
            });

            Add(new CropDef
            {
                Type = CropType.Barley, DisplayName = "Barley", Form = CropForm.Grain,
                GrowthDays = 60f, YieldPerTile = 10f, SeedCost = 5, UnitPrice = 1.1f,
                WaterDemand = 0.7f, MinFertility = 0.2f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false,
                PlantColor = Palette.Hex("B0A656"), ProduceColor = Palette.Hex("D8C879"),
                PlantsPerTile = 26, MatureHeight = 0.66f,
                Blurb = "Tolerates poor soil. Feeds livestock and the brewery alike."
            });

            Add(new CropDef
            {
                Type = CropType.Rye, DisplayName = "Rye", Form = CropForm.Grain,
                GrowthDays = 78f, YieldPerTile = 9f, SeedCost = 4, UnitPrice = 1.0f,
                WaterDemand = 0.55f, MinFertility = 0.12f,
                SowSeasons = new[] { Season.Autumn }, FrostTender = false,
                PlantColor = Palette.Hex("97974E"), ProduceColor = Palette.Hex("C9BE72"),
                PlantsPerTile = 24, MatureHeight = 0.85f,
                Blurb = "Grows where nothing else will. Overwinters happily."
            });

            Add(new CropDef
            {
                Type = CropType.Oats, DisplayName = "Oats", Form = CropForm.Grain,
                GrowthDays = 64f, YieldPerTile = 10f, SeedCost = 5, UnitPrice = 1.0f,
                WaterDemand = 1.0f, MinFertility = 0.22f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false,
                PlantColor = Palette.Hex("A5A860"), ProduceColor = Palette.Hex("DCD28A"),
                PlantsPerTile = 24, MatureHeight = 0.7f,
                Blurb = "Likes a wet spring. Good rotation partner for roots."
            });

            Add(new CropDef
            {
                Type = CropType.Corn, DisplayName = "Corn", Form = CropForm.Tall,
                GrowthDays = 85f, YieldPerTile = 18f, SeedCost = 9, UnitPrice = 1.2f,
                WaterDemand = 1.5f, MinFertility = 0.42f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("5C8F38"), ProduceColor = Palette.Hex("E8C244"),
                PlantsPerTile = 9, MatureHeight = 1.8f, RequiredLevel = 2,
                Blurb = "Heavy yields, heavy thirst. Needs rich ground and a long summer."
            });

            Add(new CropDef
            {
                Type = CropType.Onion, DisplayName = "Onions", Form = CropForm.Root,
                GrowthDays = 55f, YieldPerTile = 14f, SeedCost = 7, UnitPrice = 1.5f,
                WaterDemand = 1.0f, MinFertility = 0.38f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false,
                PlantColor = Palette.Hex("6FA050"), ProduceColor = Palette.Hex("C9A36A"),
                PlantsPerTile = 20, MatureHeight = 0.38f,
                Blurb = "Stores through winter and sells well. Hates waterlogged soil."
            });

            Add(new CropDef
            {
                Type = CropType.Potato, DisplayName = "Potatoes", Form = CropForm.Root,
                GrowthDays = 68f, YieldPerTile = 20f, SeedCost = 8, UnitPrice = 0.9f,
                WaterDemand = 1.1f, MinFertility = 0.3f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("4F8440"), ProduceColor = Palette.Hex("C2A878"),
                PlantsPerTile = 16, MatureHeight = 0.42f,
                Blurb = "The most calories per tile in the game. Feeds a crowd cheaply."
            });

            Add(new CropDef
            {
                Type = CropType.Carrot, DisplayName = "Carrots", Form = CropForm.Root,
                GrowthDays = 58f, YieldPerTile = 13f, SeedCost = 6, UnitPrice = 1.2f,
                WaterDemand = 0.95f, MinFertility = 0.35f,
                SowSeasons = new[] { Season.Spring, Season.Summer }, FrostTender = false,
                PlantColor = Palette.Hex("4C8C3C"), ProduceColor = Palette.Hex("E08430"),
                PlantsPerTile = 24, MatureHeight = 0.34f,
                Blurb = "Quick, reliable and happy in sandy ground."
            });

            Add(new CropDef
            {
                Type = CropType.Turnip, DisplayName = "Turnips", Form = CropForm.Root,
                GrowthDays = 48f, YieldPerTile = 12f, SeedCost = 4, UnitPrice = 0.8f,
                WaterDemand = 0.8f, MinFertility = 0.2f,
                SowSeasons = new[] { Season.Spring, Season.Summer, Season.Autumn }, FrostTender = false,
                PlantColor = Palette.Hex("5E9440"), ProduceColor = Palette.Hex("D9D2E0"),
                PlantsPerTile = 20, MatureHeight = 0.33f,
                Blurb = "Fast and undemanding. The filler crop between the good ones."
            });

            Add(new CropDef
            {
                Type = CropType.Beetroot, DisplayName = "Beetroot", Form = CropForm.Root,
                GrowthDays = 62f, YieldPerTile = 12f, SeedCost = 6, UnitPrice = 1.3f,
                WaterDemand = 0.9f, MinFertility = 0.33f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false,
                PlantColor = Palette.Hex("7A5A4A"), ProduceColor = Palette.Hex("8C2F4A"),
                PlantsPerTile = 20, MatureHeight = 0.36f,
                Blurb = "Deep red leaves make a striking field. Sweetens the market basket."
            });

            Add(new CropDef
            {
                Type = CropType.Cabbage, DisplayName = "Cabbage", Form = CropForm.Leafy,
                GrowthDays = 72f, YieldPerTile = 15f, SeedCost = 7, UnitPrice = 1.1f,
                WaterDemand = 1.2f, MinFertility = 0.4f,
                SowSeasons = new[] { Season.Spring, Season.Summer }, FrostTender = false,
                PlantColor = Palette.Hex("7FA86A"), ProduceColor = Palette.Hex("9FC27F"),
                PlantsPerTile = 9, MatureHeight = 0.32f,
                Blurb = "Shrugs off the first frosts. Big heads, big water bill."
            });

            Add(new CropDef
            {
                Type = CropType.Lettuce, DisplayName = "Lettuce", Form = CropForm.Leafy,
                GrowthDays = 38f, YieldPerTile = 9f, SeedCost = 5, UnitPrice = 1.6f,
                WaterDemand = 1.4f, MinFertility = 0.45f,
                SowSeasons = new[] { Season.Spring, Season.Summer }, FrostTender = true,
                PlantColor = Palette.Hex("8FC265"), ProduceColor = Palette.Hex("A8D47A"),
                PlantsPerTile = 16, MatureHeight = 0.24f,
                Blurb = "Harvested in weeks, worth good money, wilts if you look away."
            });

            Add(new CropDef
            {
                Type = CropType.Tomato, DisplayName = "Tomatoes", Form = CropForm.Vine,
                GrowthDays = 76f, YieldPerTile = 17f, SeedCost = 11, UnitPrice = 1.8f,
                WaterDemand = 1.5f, MinFertility = 0.48f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("4F8440"), ProduceColor = Palette.Hex("C8332C"),
                PlantsPerTile = 9, MatureHeight = 0.95f, RequiredLevel = 3,
                Blurb = "High value, needs staking, and one cold night ends it."
            });

            Add(new CropDef
            {
                Type = CropType.Pumpkin, DisplayName = "Pumpkins", Form = CropForm.Vine,
                GrowthDays = 90f, YieldPerTile = 16f, SeedCost = 10, UnitPrice = 1.4f,
                WaterDemand = 1.3f, MinFertility = 0.44f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("3F7A33"), ProduceColor = Palette.Hex("E08C2A"),
                PlantsPerTile = 4, MatureHeight = 0.4f, RequiredLevel = 2,
                Blurb = "Sprawling vines and an autumn payday."
            });

            Add(new CropDef
            {
                Type = CropType.Strawberry, DisplayName = "Strawberries", Form = CropForm.Vine,
                GrowthDays = 52f, YieldPerTile = 11f, SeedCost = 13, UnitPrice = 2.4f,
                WaterDemand = 1.2f, MinFertility = 0.5f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true, Perennial = true,
                PlantColor = Palette.Hex("4A8C42"), ProduceColor = Palette.Hex("D43A48"),
                PlantsPerTile = 20, MatureHeight = 0.2f, RequiredLevel = 4,
                Blurb = "Comes back each year. The luxury end of the produce market."
            });

            Add(new CropDef
            {
                Type = CropType.Sunflower, DisplayName = "Sunflowers", Form = CropForm.Tall,
                GrowthDays = 80f, YieldPerTile = 11f, SeedCost = 8, UnitPrice = 1.5f,
                WaterDemand = 0.9f, MinFertility = 0.3f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("5C8F38"), ProduceColor = Palette.Hex("F0C92E"),
                PlantsPerTile = 9, MatureHeight = 1.7f, RequiredLevel = 2,
                Blurb = "Oil and seed, and the best-looking field on the map."
            });

            Add(new CropDef
            {
                Type = CropType.Soybean, DisplayName = "Soybeans", Form = CropForm.Leafy,
                GrowthDays = 74f, YieldPerTile = 13f, SeedCost = 7, UnitPrice = 1.3f,
                WaterDemand = 1.0f, MinFertility = 0.28f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("6B9442"), ProduceColor = Palette.Hex("C7B96A"),
                PlantsPerTile = 16, MatureHeight = 0.45f, RequiredLevel = 3,
                Blurb = "Fixes nitrogen: leaves the soil better than it found it."
            });

            Add(new CropDef
            {
                Type = CropType.Flax, DisplayName = "Flax", Form = CropForm.Grain,
                GrowthDays = 66f, YieldPerTile = 8f, SeedCost = 6, UnitPrice = 2.0f,
                WaterDemand = 0.85f, MinFertility = 0.3f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false,
                PlantColor = Palette.Hex("7FA88F"), ProduceColor = Palette.Hex("8FA8D4"),
                PlantsPerTile = 26, MatureHeight = 0.6f, RequiredLevel = 3,
                Blurb = "Blue flowers, linen and oil. Industry wants every bale."
            });

            Add(new CropDef
            {
                Type = CropType.Hops, DisplayName = "Hops", Form = CropForm.Trellis,
                GrowthDays = 88f, YieldPerTile = 9f, SeedCost = 15, UnitPrice = 2.8f,
                WaterDemand = 1.3f, MinFertility = 0.45f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false, Perennial = true,
                PlantColor = Palette.Hex("5F8F3A"), ProduceColor = Palette.Hex("B6C46A"),
                PlantsPerTile = 6, MatureHeight = 2.4f, RequiredLevel = 5,
                Blurb = "Tall trellises and a high price. Breweries pay for these."
            });

            Add(new CropDef
            {
                Type = CropType.Rice, DisplayName = "Rice", Form = CropForm.Paddy,
                GrowthDays = 92f, YieldPerTile = 19f, SeedCost = 10, UnitPrice = 1.2f,
                WaterDemand = 3.2f, MinFertility = 0.3f,
                SowSeasons = new[] { Season.Spring }, FrostTender = true,
                PlantColor = Palette.Hex("7FA84A"), ProduceColor = Palette.Hex("DCCF86"),
                PlantsPerTile = 20, MatureHeight = 0.55f, RequiredLevel = 4,
                Blurb = "Must be flooded. Only worth it beside a river or a reservoir."
            });

            Add(new CropDef
            {
                Type = CropType.Grapes, DisplayName = "Vineyard", Form = CropForm.Trellis,
                GrowthDays = 120f, YieldPerTile = 12f, SeedCost = 24, UnitPrice = 3.4f,
                WaterDemand = 0.8f, MinFertility = 0.4f,
                SowSeasons = new[] { Season.Spring }, FrostTender = false, Perennial = true,
                PlantColor = Palette.Hex("52803C"), ProduceColor = Palette.Hex("6B3A66"),
                PlantsPerTile = 8, MatureHeight = 1.3f, RequiredLevel = 6,
                Blurb = "Slow to establish, then pays out every autumn. Likes a slope."
            });

            Add(new CropDef
            {
                Type = CropType.Apples, DisplayName = "Orchard", Form = CropForm.Orchard,
                GrowthDays = 150f, YieldPerTile = 14f, SeedCost = 30, UnitPrice = 2.2f,
                WaterDemand = 1.1f, MinFertility = 0.42f,
                SowSeasons = new[] { Season.Spring, Season.Autumn }, FrostTender = false, Perennial = true,
                PlantColor = Palette.Hex("457A33"), ProduceColor = Palette.Hex("C43A33"),
                PlantsPerTile = 2, MatureHeight = 2.8f, RequiredLevel = 5,
                Blurb = "Takes years to come good and then feeds the city for decades."
            });

            Add(new CropDef
            {
                Type = CropType.Pasture, DisplayName = "Pasture", Form = CropForm.Grass,
                GrowthDays = 30f, YieldPerTile = 6f, SeedCost = 3, UnitPrice = 1.4f,
                WaterDemand = 0.6f, MinFertility = 0.15f,
                SowSeasons = new[] { Season.Spring, Season.Summer, Season.Autumn },
                FrostTender = false, Perennial = true,
                PlantColor = Palette.Hex("6E9B45"), ProduceColor = Palette.Hex("B6C27A"),
                PlantsPerTile = 30, MatureHeight = 0.22f,
                Blurb = "Grazing for livestock. Cheap, and it keeps the soil alive."
            });

            Add(new CropDef
            {
                Type = CropType.Fallow, DisplayName = "Leave fallow", Form = CropForm.Grass,
                GrowthDays = 40f, YieldPerTile = 0f, SeedCost = 0, UnitPrice = 0f,
                WaterDemand = 0f, MinFertility = 0f,
                SowSeasons = new[] { Season.Spring, Season.Summer, Season.Autumn, Season.Winter },
                FrostTender = false, Perennial = true,
                PlantColor = Palette.Hex("8C8C5A"), ProduceColor = Palette.Hex("8C8C5A"),
                PlantsPerTile = 6, MatureHeight = 0.18f,
                Blurb = "Rest the field. Fertility recovers faster than under any crop."
            });
        }

        private static void Add(CropDef def)
        {
            _all.Add(def);
            _byType[def.Type] = def;
        }

        /// <summary>Crops the player has unlocked, for the radial picker.</summary>
        public static List<CropDef> UnlockedFor(int level)
        {
            EnsureBuilt();
            var result = new List<CropDef>();
            for (int i = 0; i < _all.Count; i++)
                if (_all[i].RequiredLevel <= level) result.Add(_all[i]);
            return result;
        }
    }
}
