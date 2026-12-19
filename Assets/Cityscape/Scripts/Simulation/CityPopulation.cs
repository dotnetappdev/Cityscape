using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Simulation
{
    /// <summary>
    /// People: how many live here, where they work, how educated and how happy they are, and
    /// what they want built next.
    ///
    /// Demand (the RCI bars) is the output that matters. It is not a dial the player sets - it
    /// falls out of the balance between homes and jobs, food, services and happiness, which is
    /// what makes a city feel like it has its own momentum.
    /// </summary>
    public sealed class CityPopulation
    {
        private readonly BuildingRegistry _buildings;
        private readonly WorldGrid _grid;
        private readonly CoverageFields _fields;

        public int Population { get; private set; }
        public int Housing { get; private set; }
        public int Jobs { get; private set; }
        public int FilledJobs { get; private set; }

        public float Unemployment
        {
            get
            {
                int workforce = Mathf.RoundToInt(Population * 0.62f);
                if (workforce <= 0) return 0f;
                return Mathf.Clamp01((workforce - FilledJobs) / (float)workforce);
            }
        }

        public float JobVacancy
        {
            get { return Jobs <= 0 ? 0f : Mathf.Clamp01((Jobs - FilledJobs) / (float)Jobs); }
        }

        /// <summary>0-1. The headline number the whole game pushes against.</summary>
        public float Happiness { get; private set; } = 0.6f;

        /// <summary>0-1 average education level, which gates office and tech jobs.</summary>
        public float EducationLevel { get; private set; }

        // ---- Food ------------------------------------------------------------------
        public float FoodStores { get; private set; }
        public float FoodCapacity { get; private set; }
        public float FoodConsumedPerDay { get { return Population * 0.08f; } }
        public bool Starving { get { return FoodStores <= 0.01f && Population > 0; } }

        // ---- Demand (RCI) -------------------------------------------------------------
        public float ResidentialDemand { get; private set; } = 0.6f;
        public float CommercialDemand { get; private set; } = 0.2f;
        public float IndustrialDemand { get; private set; } = 0.3f;
        public float OfficeDemand { get; private set; }
        public float FarmDemand { get; private set; } = 0.4f;

        /// <summary>Breakdown of what is making people unhappy, for the HUD.</summary>
        public readonly Dictionary<string, float> HappinessFactors = new Dictionary<string, float>();

        public CityPopulation(BuildingRegistry buildings, WorldGrid grid, CoverageFields fields)
        {
            _buildings = buildings;
            _grid = grid;
            _fields = fields;
        }

        /// <summary>Food delivered by the farming system.</summary>
        public void AddFood(float amount)
        {
            FoodStores = Mathf.Clamp(FoodStores + amount, 0f, Mathf.Max(100f, FoodCapacity));
        }

        /// <summary>
        /// Restores the headline figures from a save. Housing, jobs and per-building occupancy
        /// are deliberately not stored - they are recounted from the standing buildings on the
        /// first tick, so they can never disagree with what is actually on the map.
        /// </summary>
        public void RestoreFrom(int population, float happiness, float educationLevel, float foodStores)
        {
            Population = Mathf.Max(0, population);
            Happiness = Mathf.Clamp01(happiness);
            EducationLevel = Mathf.Clamp01(educationLevel);
            FoodStores = Mathf.Max(0f, foodStores);
        }

        public void TickDay(float days, CityEconomy economy, UtilityNetworks utilities, RoadNetwork roads)
        {
            RecountStock();
            AssignOccupantsAndJobs(days, utilities);
            ConsumeFood(days);
            UpdateHappiness(days, economy, utilities, roads);
            UpdateDemand();
        }

        /// <summary>Totals the standing stock of homes, jobs and food storage.</summary>
        private void RecountStock()
        {
            Housing = 0;
            Jobs = 0;
            FoodCapacity = 0f;

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete) continue;

                // A home with no water or power is not a home anyone will take.
                bool habitable = b.HasRoadAccess && (b.Def.PowerDemand <= 0.01f || b.HasPower)
                                                 && (b.Def.WaterDemand <= 0.01f || b.HasWater);

                if (b.Def.Residents > 0 && habitable) Housing += b.Def.Residents;
                if (b.Def.Jobs > 0 && b.HasRoadAccess) Jobs += b.Def.Jobs;
                FoodCapacity += b.Def.FoodStorage;
            }

            FoodCapacity = Mathf.Max(FoodCapacity, 150f);   // a starting cache so day one is survivable
        }

        /// <summary>
        /// Moves people in and out, and fills jobs. Migration is gradual: a city that suddenly
        /// builds a thousand homes fills them over weeks, not instantly.
        /// </summary>
        private void AssignOccupantsAndJobs(float days, UtilityNetworks utilities)
        {
            // Target population is bounded by housing, and by how appealing the city is.
            float appeal = Mathf.Lerp(0.35f, 1f, Happiness);
            if (Starving) appeal *= 0.4f;

            int target = Mathf.RoundToInt(Housing * appeal);
            float rate = 1f - Mathf.Exp(-days * 0.22f);
            Population = Mathf.RoundToInt(Mathf.Lerp(Population, target, rate));
            Population = Mathf.Max(0, Population);

            // Distribute residents into homes, best first so the nicest blocks fill up.
            int remaining = Population;
            FilledJobs = 0;

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;

            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete) continue;

                if (b.Def.Residents > 0)
                {
                    bool habitable = b.HasRoadAccess && (b.Def.PowerDemand <= 0.01f || b.HasPower)
                                                     && (b.Def.WaterDemand <= 0.01f || b.HasWater);
                    if (!habitable) { b.Occupants = 0; continue; }

                    int take = Mathf.Min(b.Def.Residents, remaining);
                    b.Occupants = take;
                    remaining -= take;
                }
            }

            // Workforce fills jobs. Educated workers are needed for offices, so an uneducated
            // city leaves its office towers half empty however much it builds.
            int workforce = Mathf.RoundToInt(Population * 0.62f);
            int availableWorkers = workforce;

            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete || b.Def.Jobs <= 0) { if (b != null) b.StaffedJobs = 0; continue; }
                if (!b.HasRoadAccess) { b.StaffedJobs = 0; continue; }

                float skillGate = 1f;
                if (b.Def.GrowsIn == ZoneType.Office || b.Def.Id == "tech_park")
                    skillGate = Mathf.Clamp01(EducationLevel * 1.4f);

                int want = Mathf.RoundToInt(b.Def.Jobs * skillGate);
                int take = Mathf.Clamp(want, 0, availableWorkers);
                b.StaffedJobs = take;
                availableWorkers -= take;
                FilledJobs += take;
            }

            EducationLevel = Mathf.Lerp(EducationLevel, _fields.AverageEducation, 1f - Mathf.Exp(-days * 0.06f));
        }

        private void ConsumeFood(float days)
        {
            float eaten = FoodConsumedPerDay * days;
            FoodStores = Mathf.Max(0f, FoodStores - eaten);

            // Spoilage: food does not keep forever without storage to put it in.
            float spoilRate = FoodCapacity > 0f ? Mathf.Clamp01(FoodStores / FoodCapacity) : 1f;
            FoodStores *= Mathf.Lerp(1f, 0.985f, spoilRate * days);
        }

        /// <summary>
        /// Happiness is a weighted sum of everything the city is failing at. Keeping the factors
        /// in a dictionary means the HUD can show the player exactly which one is biting.
        /// </summary>
        private void UpdateHappiness(float days, CityEconomy economy, UtilityNetworks utilities, RoadNetwork roads)
        {
            HappinessFactors.Clear();

            float score = 0.78f;

            float tax = economy.AverageTaxUnhappiness();
            if (tax > 0.01f) { score -= tax * 0.30f; HappinessFactors["Taxes"] = -tax * 0.30f; }

            float unemployment = Unemployment;
            if (unemployment > 0.06f)
            {
                float penalty = (unemployment - 0.06f) * 0.9f;
                score -= penalty;
                HappinessFactors["Unemployment"] = -penalty;
            }

            if (Starving)
            {
                score -= 0.45f;
                HappinessFactors["Food shortage"] = -0.45f;
            }
            else if (FoodStores < FoodConsumedPerDay * 5f && Population > 0)
            {
                score -= 0.14f;
                HappinessFactors["Low food stores"] = -0.14f;
            }

            float powerShortfall = 1f - utilities.PowerBalance;
            if (powerShortfall > 0.02f)
            {
                score -= powerShortfall * 0.32f;
                HappinessFactors["Power cuts"] = -powerShortfall * 0.32f;
            }

            float waterShortfall = 1f - utilities.WaterBalance;
            if (waterShortfall > 0.02f)
            {
                score -= waterShortfall * 0.34f;
                HappinessFactors["Water shortage"] = -waterShortfall * 0.34f;
            }

            float sewageShortfall = 1f - utilities.SewageBalance;
            if (sewageShortfall > 0.02f)
            {
                score -= sewageShortfall * 0.22f;
                HappinessFactors["Sewage backing up"] = -sewageShortfall * 0.22f;
            }

            float pollution = _fields.AveragePollution;
            if (pollution > 0.08f)
            {
                score -= (pollution - 0.08f) * 0.5f;
                HappinessFactors["Pollution"] = -(pollution - 0.08f) * 0.5f;
            }

            float leisure = _fields.AverageLeisure;
            score += leisure * 0.14f;
            if (leisure > 0.02f) HappinessFactors["Parks and leisure"] = leisure * 0.14f;

            float health = _fields.AverageHealth;
            score += health * 0.1f;
            if (health > 0.02f) HappinessFactors["Healthcare"] = health * 0.1f;

            float education = _fields.AverageEducation;
            score += education * 0.08f;
            if (education > 0.02f) HappinessFactors["Schools"] = education * 0.08f;

            if (economy.Funds < 0)
            {
                score -= 0.12f;
                HappinessFactors["City in debt"] = -0.12f;
            }

            // Happiness moves slowly, so one bad day does not empty the city.
            Happiness = Mathf.Lerp(Happiness, Mathf.Clamp01(score), 1f - Mathf.Exp(-days * 0.3f));
        }

        /// <summary>
        /// Demand for each zone. The shape of this function is the shape of the game's pacing:
        /// housing demand rises when there are jobs going spare, commercial demand rises with
        /// population, industry demand rises when nobody has work.
        /// </summary>
        private void UpdateDemand()
        {
            float housingPressure = Housing <= 0 ? 1f : Mathf.Clamp01(1f - (Housing - Population) / Mathf.Max(20f, Housing * 0.25f));
            float jobPull = Mathf.Clamp01(JobVacancy * 1.6f);

            ResidentialDemand = Mathf.Clamp01(housingPressure * 0.65f + jobPull * 0.35f) * Mathf.Lerp(0.3f, 1f, Happiness);

            // Shops want customers; they appear once there are people to serve.
            float customers = Mathf.Clamp01(Population / 320f);
            float shopSupply = Mathf.Clamp01(_buildings.SumCompleted(b => b.Def.GrowsIn == ZoneType.CommercialLow || b.Def.GrowsIn == ZoneType.CommercialHigh ? b.Def.Jobs : 0f) / Mathf.Max(40f, Population * 0.25f));
            CommercialDemand = Mathf.Clamp01(customers - shopSupply * 0.8f + 0.1f);

            // Industry soaks up unemployment, but nobody wants more of it once the air is bad.
            float pollutionBrake = Mathf.Clamp01(1f - _fields.AveragePollution * 1.5f);
            IndustrialDemand = Mathf.Clamp01(Unemployment * 1.5f + 0.1f) * pollutionBrake;

            // Offices need an educated workforce before they are worth zoning at all.
            OfficeDemand = Mathf.Clamp01((EducationLevel - 0.25f) * 1.8f) * Mathf.Clamp01(Unemployment * 1.2f + 0.2f);

            // Farm demand tracks how close the city is to running out of food.
            float foodDays = FoodConsumedPerDay <= 0.01f ? 99f : FoodStores / FoodConsumedPerDay;
            FarmDemand = Mathf.Clamp01(1f - foodDays / 30f);
        }

        /// <summary>Demand for a zone type, for the zoning system and the RCI bars.</summary>
        public float DemandFor(ZoneType zone)
        {
            switch (zone)
            {
                case ZoneType.ResidentialLow: return ResidentialDemand;
                case ZoneType.ResidentialMedium: return ResidentialDemand * 0.85f;
                case ZoneType.ResidentialHigh: return ResidentialDemand * 0.7f;
                case ZoneType.CommercialLow: return CommercialDemand;
                case ZoneType.CommercialHigh: return CommercialDemand * 0.8f;
                case ZoneType.Office: return OfficeDemand;
                case ZoneType.Industrial: return IndustrialDemand;
                case ZoneType.Farmland: return FarmDemand;
                default: return 0f;
            }
        }

        /// <summary>The single worst thing about the city right now, for the HUD summary line.</summary>
        public string BiggestComplaint()
        {
            string worst = null;
            float worstValue = 0f;
            foreach (var kv in HappinessFactors)
            {
                if (kv.Value < worstValue)
                {
                    worstValue = kv.Value;
                    worst = kv.Key;
                }
            }
            return worst;
        }
    }
}
