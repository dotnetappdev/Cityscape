using UnityEngine;
using Cityscape.Farming;

namespace Cityscape.Core
{
    /// <summary>
    /// Game time: days, seasons, years, and the day/night cycle.
    ///
    /// One in-game day is a minute of real time at normal speed. Seasons are 30 days, which
    /// means a crop with a 70-day growing season genuinely spans more than two seasons and the
    /// player has to think about frost.
    /// </summary>
    public sealed class GameClock : MonoBehaviour
    {
        public const float RealSecondsPerDay = 60f;
        public const int DaysPerSeason = 30;
        public const int SeasonsPerYear = 4;
        public const int DaysPerYear = DaysPerSeason * SeasonsPerYear;

        /// <summary>Total elapsed days, fractional.</summary>
        public float TotalDays { get; private set; }

        public int DayNumber { get { return Mathf.FloorToInt(TotalDays); } }
        public int Year { get { return DayNumber / DaysPerYear + 1; } }
        public int DayOfYear { get { return DayNumber % DaysPerYear; } }
        public int DayOfSeason { get { return DayOfYear % DaysPerSeason + 1; } }
        public Season Season { get { return (Season)((DayOfYear / DaysPerSeason) % SeasonsPerYear); } }

        /// <summary>0 at midnight, 0.5 at midday.</summary>
        public float TimeOfDay { get { return TotalDays - Mathf.Floor(TotalDays); } }

        /// <summary>Position through the year, 0-1, used for seasonal colour and sun angle.</summary>
        public float YearProgress { get { return DayOfYear / (float)DaysPerYear; } }

        /// <summary>True between dusk and dawn, when windows light up.</summary>
        public bool IsNight { get { return TimeOfDay < 0.25f || TimeOfDay > 0.80f; } }

        /// <summary>0 in full daylight, 1 in the middle of the night.</summary>
        public float Darkness
        {
            get
            {
                float t = TimeOfDay;
                if (t < 0.22f) return Mathf.InverseLerp(0.22f, 0.05f, t);
                if (t > 0.78f) return Mathf.InverseLerp(0.78f, 0.95f, t);
                return 0f;
            }
        }

        // ---- Speed controls -----------------------------------------------------------

        public static readonly float[] SpeedSteps = { 0f, 1f, 3f, 9f };
        private int _speedIndex = 1;

        public int SpeedIndex
        {
            get { return _speedIndex; }
            set
            {
                int clamped = Mathf.Clamp(value, 0, SpeedSteps.Length - 1);
                if (clamped == _speedIndex) return;
                _speedIndex = clamped;
                if (SpeedChanged != null) SpeedChanged(_speedIndex);
            }
        }

        public float Speed { get { return SpeedSteps[_speedIndex]; } }
        public bool IsPaused { get { return _speedIndex == 0; } }

        public event System.Action<int> SpeedChanged;
        public event System.Action<int> DayElapsed;        // new day number
        public event System.Action<Season> SeasonChanged;
        public event System.Action<int> YearElapsed;

        private int _lastDay = -1;
        private Season _lastSeason = Farming.Season.Spring;
        private int _lastYear = 1;

        /// <summary>
        /// Fractional days elapsed this frame. Every simulation system takes this rather than
        /// Time.deltaTime, so pausing and fast-forward work everywhere for free.
        /// </summary>
        public float DeltaDays { get; private set; }

        private void Awake()
        {
            _lastSeason = Season;
            _lastDay = DayNumber;
        }

        private void Update()
        {
            DeltaDays = IsPaused ? 0f : (Time.deltaTime / RealSecondsPerDay) * Speed;
            if (DeltaDays <= 0f) return;

            TotalDays += DeltaDays;

            int day = DayNumber;
            if (day != _lastDay)
            {
                _lastDay = day;
                if (DayElapsed != null) DayElapsed(day);
            }

            Season season = Season;
            if (season != _lastSeason)
            {
                _lastSeason = season;
                if (SeasonChanged != null) SeasonChanged(season);
            }

            int year = Year;
            if (year != _lastYear)
            {
                _lastYear = year;
                if (YearElapsed != null) YearElapsed(year);
            }
        }

        public void TogglePause()
        {
            SpeedIndex = IsPaused ? 1 : 0;
        }

        public void SetTime(float totalDays)
        {
            TotalDays = Mathf.Max(0f, totalDays);
            _lastDay = DayNumber;
            _lastSeason = Season;
            _lastYear = Year;
        }

        /// <summary>"Spring, day 14, year 3" - used in the HUD and in save file names.</summary>
        public string Describe()
        {
            return string.Format("{0}, day {1}, year {2}", Season, DayOfSeason, Year);
        }

        public string DescribeClock()
        {
            int minutes = Mathf.FloorToInt(TimeOfDay * 24f * 60f);
            return string.Format("{0:00}:{1:00}", minutes / 60, minutes % 60);
        }

        /// <summary>
        /// How cold it is, 0-1, from the season and the time of day. Drives frost, which is what
        /// kills tender crops.
        /// </summary>
        public float Coldness()
        {
            float seasonal;
            switch (Season)
            {
                case Farming.Season.Winter: seasonal = 0.9f; break;
                case Farming.Season.Autumn: seasonal = 0.45f; break;
                case Farming.Season.Spring: seasonal = 0.35f; break;
                default: seasonal = 0.08f; break;
            }

            // Within a season, slide towards the next one so there is no hard edge.
            float through = (DayOfYear % DaysPerSeason) / (float)DaysPerSeason;
            Season next = (Season)(((int)Season + 1) % SeasonsPerYear);
            float nextSeasonal;
            switch (next)
            {
                case Farming.Season.Winter: nextSeasonal = 0.9f; break;
                case Farming.Season.Autumn: nextSeasonal = 0.45f; break;
                case Farming.Season.Spring: nextSeasonal = 0.35f; break;
                default: nextSeasonal = 0.08f; break;
            }

            float blended = Mathf.Lerp(seasonal, nextSeasonal, through);
            // Nights are colder, which is when frost actually lands.
            return Mathf.Clamp01(blended + Darkness * 0.18f);
        }

        /// <summary>True when it is cold enough tonight to kill tender crops.</summary>
        public bool IsFrosty()
        {
            return Coldness() > 0.72f;
        }
    }
}
