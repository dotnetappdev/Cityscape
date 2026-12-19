using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;

namespace Cityscape.Progression
{
    /// <summary>One thing the player can achieve, with the XP it is worth.</summary>
    public sealed class Milestone
    {
        public string Id;
        public string Title;
        public string Description;
        public int XpReward;

        /// <summary>Evaluated each day; returns true once achieved.</summary>
        public System.Func<MilestoneContext, bool> Condition;

        /// <summary>Progress towards it, 0-1, for the achievements list.</summary>
        public System.Func<MilestoneContext, float> Progress;

        public bool Achieved;
    }

    /// <summary>Everything a milestone condition is allowed to look at.</summary>
    public struct MilestoneContext
    {
        public int Population;
        public int Funds;
        public float Happiness;
        public int RoadTiles;
        public int BuildingCount;
        public int CultivatedTiles;
        public float FoodStores;
        public float PowerSupply;
        public float AverageLandValue;
        public float AveragePollution;
        public float EducationLevel;
        public int DistinctCropsGrown;
        public int BridgeCount;
        public int DayNumber;
        public BuildingRegistry Buildings;
    }

    /// <summary>
    /// Experience and levels.
    ///
    /// Levels are the pacing mechanism: they gate the catalogue, so a new player is handed a
    /// small, comprehensible set of tools and earns the rest by actually running a city. XP comes
    /// from building, from growth, and from milestones - the last of which exist to point the
    /// player at things they might not otherwise try, like crossing a river or feeding a town
    /// entirely from its own fields.
    /// </summary>
    public sealed class XpSystem
    {
        public int Level { get; private set; } = 1;
        public int Xp { get; private set; }

        /// <summary>XP needed to reach the next level from the start of this one.</summary>
        public int XpForNextLevel { get { return XpRequiredFor(Level + 1); } }
        public int XpIntoLevel { get { return Xp - XpRequiredFor(Level); } }
        public int XpSpanOfLevel { get { return XpRequiredFor(Level + 1) - XpRequiredFor(Level); } }
        public float LevelProgress
        {
            get
            {
                int span = XpSpanOfLevel;
                return span <= 0 ? 1f : Mathf.Clamp01(XpIntoLevel / (float)span);
            }
        }

        public const int MaxLevel = 12;

        private readonly List<Milestone> _milestones = new List<Milestone>();
        public IReadOnlyList<Milestone> Milestones { get { return _milestones; } }

        public event System.Action<int> LevelUp;                 // new level
        public event System.Action<Milestone> MilestoneAchieved;
        public event System.Action<int, string> XpGained;        // amount, reason

        public XpSystem()
        {
            BuildMilestones();
        }

        /// <summary>
        /// A deliberately steep curve. Early levels come quickly so the catalogue opens up while
        /// the player is still learning; later ones take a real city.
        /// </summary>
        public static int XpRequiredFor(int level)
        {
            if (level <= 1) return 0;
            int total = 0;
            for (int l = 2; l <= level; l++)
                total += 120 + (l - 2) * (l - 2) * 85 + (l - 2) * 180;
            return total;
        }

        public void Award(int amount, string reason)
        {
            if (amount <= 0) return;
            Xp += amount;
            if (XpGained != null) XpGained(amount, reason);

            while (Level < MaxLevel && Xp >= XpRequiredFor(Level + 1))
            {
                Level++;
                if (LevelUp != null) LevelUp(Level);
            }
        }

        /// <summary>Title shown beside the level number.</summary>
        public string LevelTitle()
        {
            switch (Level)
            {
                case 1: return "Homestead";
                case 2: return "Hamlet";
                case 3: return "Village";
                case 4: return "Small town";
                case 5: return "Town";
                case 6: return "Large town";
                case 7: return "Small city";
                case 8: return "City";
                case 9: return "Large city";
                case 10: return "Metropolis";
                case 11: return "Conurbation";
                default: return "Megalopolis";
            }
        }

        /// <summary>Checks every outstanding milestone. Called once per in-game day.</summary>
        public void EvaluateMilestones(MilestoneContext context)
        {
            for (int i = 0; i < _milestones.Count; i++)
            {
                Milestone m = _milestones[i];
                if (m.Achieved) continue;
                if (m.Condition == null || !m.Condition(context)) continue;

                m.Achieved = true;
                Award(m.XpReward, m.Title);
                if (MilestoneAchieved != null) MilestoneAchieved(m);
            }
        }

        public int AchievedCount()
        {
            int n = 0;
            for (int i = 0; i < _milestones.Count; i++) if (_milestones[i].Achieved) n++;
            return n;
        }

        private void Add(string id, string title, string description, int xp,
                         System.Func<MilestoneContext, bool> condition,
                         System.Func<MilestoneContext, float> progress = null)
        {
            _milestones.Add(new Milestone
            {
                Id = id,
                Title = title,
                Description = description,
                XpReward = xp,
                Condition = condition,
                Progress = progress
            });
        }

        private void BuildMilestones()
        {
            // ---- First steps -------------------------------------------------------
            Add("first_road", "Somewhere to start", "Lay your first stretch of road.", 40,
                c => c.RoadTiles >= 5,
                c => Mathf.Clamp01(c.RoadTiles / 5f));

            Add("first_home", "First neighbours", "House your first residents.", 60,
                c => c.Population >= 10,
                c => Mathf.Clamp01(c.Population / 10f));

            Add("first_harvest", "First harvest", "Bring in a crop from your own fields.", 80,
                c => c.FoodStores >= 60f && c.CultivatedTiles > 0,
                c => Mathf.Clamp01(c.FoodStores / 60f));

            Add("lights_on", "Lights on", "Generate power for the first time.", 70,
                c => c.PowerSupply > 1f,
                c => Mathf.Clamp01(c.PowerSupply / 1f));

            // ---- Growth -------------------------------------------------------------
            Add("pop_100", "A proper village", "Reach 100 residents.", 150,
                c => c.Population >= 100,
                c => Mathf.Clamp01(c.Population / 100f));

            Add("pop_500", "Market town", "Reach 500 residents.", 300,
                c => c.Population >= 500,
                c => Mathf.Clamp01(c.Population / 500f));

            Add("pop_2000", "City limits", "Reach 2,000 residents.", 700,
                c => c.Population >= 2000,
                c => Mathf.Clamp01(c.Population / 2000f));

            Add("pop_10000", "Metropolis", "Reach 10,000 residents.", 2000,
                c => c.Population >= 10000,
                c => Mathf.Clamp01(c.Population / 10000f));

            // ---- Engineering ----------------------------------------------------------
            Add("first_bridge", "Across the water", "Build a bridge over a river or inlet.", 180,
                c => c.BridgeCount >= 1);

            Add("airport", "Wheels up", "Open an airport terminal and a runway.", 500,
                c => c.Buildings != null && c.Buildings.CountOf("airport_terminal") >= 1
                                         && c.Buildings.CountOf("runway") >= 1);

            Add("clean_power", "Clean power", "Run the city on wind, solar or hydro.", 420,
                c => c.Buildings != null &&
                     (c.Buildings.CountOf("power_wind") >= 3 || c.Buildings.CountOf("power_solar") >= 1
                      || c.Buildings.CountOf("power_hydro") >= 1));

            // ---- Farming --------------------------------------------------------------
            Add("five_crops", "Mixed farming", "Grow five different crops at once.", 220,
                c => c.DistinctCropsGrown >= 5,
                c => Mathf.Clamp01(c.DistinctCropsGrown / 5f));

            Add("ten_crops", "Master of the soil", "Grow ten different crops at once.", 480,
                c => c.DistinctCropsGrown >= 10,
                c => Mathf.Clamp01(c.DistinctCropsGrown / 10f));

            Add("self_sufficient", "Self-sufficient", "Keep a month of food in store for a city of 500.", 400,
                c => c.Population >= 500 && c.FoodStores >= c.Population * 0.08f * 30f);

            // ---- Governance -------------------------------------------------------------
            Add("happy_city", "Somewhere people want to live", "Hold happiness above 80% with 1,000 residents.", 600,
                c => c.Population >= 1000 && c.Happiness >= 0.8f);

            Add("rich_city", "In the black", "Bank 100,000 credits.", 500,
                c => c.Funds >= 100000,
                c => Mathf.Clamp01(c.Funds / 100000f));

            Add("clean_city", "Clean air", "Keep pollution under 5% with 2,000 residents.", 650,
                c => c.Population >= 2000 && c.AveragePollution <= 0.05f);

            Add("educated", "A learned city", "Reach 70% average education.", 550,
                c => c.EducationLevel >= 0.7f,
                c => Mathf.Clamp01(c.EducationLevel / 0.7f));

            Add("desirable", "Prime real estate", "Reach 70% average land value.", 600,
                c => c.AverageLandValue >= 0.7f,
                c => Mathf.Clamp01(c.AverageLandValue / 0.7f));

            Add("centenary", "A hundred years", "Govern the same city for a hundred years.", 1200,
                c => c.DayNumber >= 36500,
                c => Mathf.Clamp01(c.DayNumber / 36500f));
        }

        // ---- Save / load -----------------------------------------------------------------

        public string SerialiseAchieved()
        {
            var sb = new System.Text.StringBuilder();
            for (int i = 0; i < _milestones.Count; i++)
                if (_milestones[i].Achieved) sb.Append(_milestones[i].Id).Append(',');
            return sb.ToString();
        }

        public void RestoreFrom(int level, int xp, string achievedCsv)
        {
            Level = Mathf.Clamp(level, 1, MaxLevel);
            Xp = Mathf.Max(0, xp);

            if (string.IsNullOrEmpty(achievedCsv)) return;
            var set = new HashSet<string>(achievedCsv.Split(','));
            for (int i = 0; i < _milestones.Count; i++)
                _milestones[i].Achieved = set.Contains(_milestones[i].Id);
        }
    }
}
