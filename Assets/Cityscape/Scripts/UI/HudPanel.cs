using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Core;
using Cityscape.Progression;
using Cityscape.Simulation;
using Cityscape.Util;
using Cityscape.Weather;
using Cityscape.World;

namespace Cityscape.UI
{
    /// <summary>
    /// The bar along the top: money, the date, the weather, population and happiness, the
    /// utility meters, the demand bars, the level and the speed controls.
    ///
    /// Everything here is a number the player needs at a glance while doing something else, so
    /// it is laid out left to right in the order they tend to be checked, and each value carries
    /// a word as well as a colour - "Power 82%" rather than a green pip.
    /// </summary>
    public sealed class HudPanel : MonoBehaviour
    {
        private RectTransform _root;

        private Text _funds;
        private Text _fundsDelta;
        private Text _date;
        private Text _clock;
        private Text _weather;
        private Text _population;
        private Text _happiness;
        private Text _complaint;
        private Text _levelText;
        private Image _levelBar;

        private Image _powerBar;
        private Image _waterBar;
        private Image _sewageBar;
        private Image _foodBar;
        private Text _powerText;
        private Text _waterText;
        private Text _sewageText;
        private Text _foodText;

        private Image _demandResidential;
        private Image _demandCommercial;
        private Image _demandIndustrial;

        private readonly List<UiButton> _speedButtons = new List<UiButton>();
        private UiButton _overlayButton;

        // Bound by the bootstrap.
        public GameClock Clock;
        public CityEconomy Economy;
        public CityPopulation Population;
        public UtilityNetworks Utilities;
        public WeatherSystem Weather;
        public XpSystem Xp;
        public System.Action<int> SpeedRequested;
        public System.Action OverlayMenuRequested;

        private float _refreshTimer;

        public void Build(Transform canvas)
        {
            _root = UiTheme.CreateRect("Hud", canvas);
            UiTheme.Anchor(_root, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0.5f, 1f),
                Vector2.zero, new Vector2(0f, 64f * UiTheme.Scale));

            Image bar = UiTheme.CreateBorderedPanel("Bar", _root, UiTheme.PanelColor, UiTheme.EdgeColor);
            UiTheme.Stretch(bar.rectTransform);

            float x = UiTheme.Pad;

            // ---- Money ---------------------------------------------------------
            _funds = AddLabel(bar.transform, "Funds", "0", UiTheme.FontLarge, UiTheme.TextColor, ref x, 150f);
            _fundsDelta = AddLabel(bar.transform, "FundsDelta", "", UiTheme.FontSmall, UiTheme.DimTextColor, ref x, 90f);

            AddSeparator(bar.transform, ref x);

            // ---- Date and weather --------------------------------------------------
            _date = AddLabel(bar.transform, "Date", "", UiTheme.FontBody, UiTheme.TextColor, ref x, 190f);
            _clock = AddLabel(bar.transform, "Clock", "", UiTheme.FontSmall, UiTheme.DimTextColor, ref x, 56f);
            _weather = AddLabel(bar.transform, "Weather", "", UiTheme.FontBody, UiTheme.AccentColor, ref x, 110f);

            AddSeparator(bar.transform, ref x);

            // ---- People -----------------------------------------------------------
            _population = AddLabel(bar.transform, "Population", "", UiTheme.FontBody, UiTheme.TextColor, ref x, 150f);
            _happiness = AddLabel(bar.transform, "Happiness", "", UiTheme.FontBody, UiTheme.TextColor, ref x, 130f);

            AddSeparator(bar.transform, ref x);

            // ---- Utility meters ------------------------------------------------------
            AddMeter(bar.transform, "Power", ref x, out _powerBar, out _powerText);
            AddMeter(bar.transform, "Water", ref x, out _waterBar, out _waterText);
            AddMeter(bar.transform, "Sewage", ref x, out _sewageBar, out _sewageText);
            AddMeter(bar.transform, "Food", ref x, out _foodBar, out _foodText);

            AddSeparator(bar.transform, ref x);

            // ---- Demand ---------------------------------------------------------------
            AddDemandBars(bar.transform, ref x);

            // ---- Level, pinned to the right ----------------------------------------------
            BuildLevelBlock(bar.transform);
            BuildSpeedControls(bar.transform);

            // A single line under the bar for the biggest current complaint.
            _complaint = UiTheme.CreateText("Complaint", _root, "", UiTheme.FontSmall, UiTheme.WarningColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(_complaint.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 1f),
                new Vector2(UiTheme.Pad, -2f), new Vector2(-UiTheme.Pad * 2f, 18f * UiTheme.Scale));

            Refresh();
        }

        private Text AddLabel(Transform parent, string name, string content, int fontSize, Color color, ref float x, float width)
        {
            Text text = UiTheme.CreateText(name, parent, content, fontSize, color, TextAnchor.MiddleLeft);
            UiTheme.Anchor(text.rectTransform, new Vector2(0f, 0.5f), new Vector2(0f, 0.5f), new Vector2(0f, 0.5f),
                new Vector2(x, 0f), new Vector2(width * UiTheme.Scale, 24f * UiTheme.Scale));
            x += (width + 4f) * UiTheme.Scale;
            return text;
        }

        private void AddSeparator(Transform parent, ref float x)
        {
            Image line = UiTheme.CreatePanel("Separator", parent, UiTheme.EdgeColor);
            line.raycastTarget = false;
            UiTheme.Anchor(line.rectTransform, new Vector2(0f, 0.5f), new Vector2(0f, 0.5f), new Vector2(0f, 0.5f),
                new Vector2(x, 0f), new Vector2(Mathf.Max(1f, UiTheme.Scale), 32f * UiTheme.Scale));
            x += 10f * UiTheme.Scale;
        }

        /// <summary>A small labelled bar. The label carries the number so colour is never the only cue.</summary>
        private void AddMeter(Transform parent, string label, ref float x, out Image bar, out Text text)
        {
            RectTransform holder = UiTheme.CreateRect("Meter " + label, parent);
            UiTheme.Anchor(holder, new Vector2(0f, 0.5f), new Vector2(0f, 0.5f), new Vector2(0f, 0.5f),
                new Vector2(x, 0f), new Vector2(104f * UiTheme.Scale, 34f * UiTheme.Scale));

            text = UiTheme.CreateText("Label", holder, label, UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(text.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                Vector2.zero, new Vector2(0f, 15f * UiTheme.Scale));

            Image track = UiTheme.CreatePanel("Track", holder, new Color(0f, 0f, 0f, 0.5f));
            UiTheme.Anchor(track.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 0f),
                Vector2.zero, new Vector2(0f, 8f * UiTheme.Scale));
            track.raycastTarget = false;

            bar = UiTheme.CreatePanel("Fill", track.transform, UiTheme.PositiveColor);
            bar.raycastTarget = false;
            RectTransform fill = bar.rectTransform;
            fill.anchorMin = new Vector2(0f, 0f);
            fill.anchorMax = new Vector2(0f, 1f);
            fill.pivot = new Vector2(0f, 0.5f);
            fill.anchoredPosition = Vector2.zero;
            fill.sizeDelta = Vector2.zero;

            x += 112f * UiTheme.Scale;
        }

        private void AddDemandBars(Transform parent, ref float x)
        {
            RectTransform holder = UiTheme.CreateRect("Demand", parent);
            UiTheme.Anchor(holder, new Vector2(0f, 0.5f), new Vector2(0f, 0.5f), new Vector2(0f, 0.5f),
                new Vector2(x, 0f), new Vector2(96f * UiTheme.Scale, 40f * UiTheme.Scale));

            Text label = UiTheme.CreateText("Label", holder, "Demand", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(label.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                Vector2.zero, new Vector2(0f, 14f * UiTheme.Scale));

            // Three vertical bars, labelled R, C and I like the original.
            _demandResidential = AddDemandBar(holder, "R", 0, UiTheme.PositiveColor);
            _demandCommercial = AddDemandBar(holder, "C", 1, UiTheme.AccentColor);
            _demandIndustrial = AddDemandBar(holder, "I", 2, UiTheme.WarningColor);

            x += 104f * UiTheme.Scale;
        }

        private Image AddDemandBar(RectTransform holder, string letter, int index, Color color)
        {
            float width = 18f * UiTheme.Scale;
            float spacing = 10f * UiTheme.Scale;
            float offsetX = index * (width + spacing);

            Image track = UiTheme.CreatePanel("Track " + letter, holder, new Color(0f, 0f, 0f, 0.5f));
            UiTheme.Anchor(track.rectTransform, new Vector2(0f, 0f), new Vector2(0f, 0f), new Vector2(0f, 0f),
                new Vector2(offsetX, 0f), new Vector2(width, 22f * UiTheme.Scale));
            track.raycastTarget = false;

            Image fill = UiTheme.CreatePanel("Fill", track.transform, ColorVision.Adapt(color, AccessibilitySettings.Instance.ColorMode));
            fill.raycastTarget = false;
            RectTransform rect = fill.rectTransform;
            rect.anchorMin = new Vector2(0f, 0f);
            rect.anchorMax = new Vector2(1f, 0f);
            rect.pivot = new Vector2(0.5f, 0f);
            rect.anchoredPosition = Vector2.zero;
            rect.sizeDelta = Vector2.zero;

            Text text = UiTheme.CreateText("Letter", track.transform, letter, UiTheme.FontSmall, UiTheme.TextColor, TextAnchor.LowerCenter);
            UiTheme.Anchor(text.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f), new Vector2(0.5f, 1f),
                new Vector2(0f, -1f), new Vector2(width, 14f * UiTheme.Scale));

            return fill;
        }

        private void BuildLevelBlock(Transform parent)
        {
            RectTransform holder = UiTheme.CreateRect("Level", parent);
            UiTheme.Anchor(holder, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(-190f * UiTheme.Scale, 0f), new Vector2(190f * UiTheme.Scale, 36f * UiTheme.Scale));

            _levelText = UiTheme.CreateText("Text", holder, "", UiTheme.FontSmall, UiTheme.TextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(_levelText.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                Vector2.zero, new Vector2(0f, 16f * UiTheme.Scale));

            Image track = UiTheme.CreatePanel("Track", holder, new Color(0f, 0f, 0f, 0.5f));
            UiTheme.Anchor(track.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 0f),
                Vector2.zero, new Vector2(0f, 8f * UiTheme.Scale));
            track.raycastTarget = false;

            _levelBar = UiTheme.CreatePanel("Fill", track.transform, UiTheme.AccentColor);
            _levelBar.raycastTarget = false;
            RectTransform fill = _levelBar.rectTransform;
            fill.anchorMin = new Vector2(0f, 0f);
            fill.anchorMax = new Vector2(0f, 1f);
            fill.pivot = new Vector2(0f, 0.5f);
            fill.anchoredPosition = Vector2.zero;
            fill.sizeDelta = Vector2.zero;
        }

        private void BuildSpeedControls(Transform parent)
        {
            string[] labels = { "II", "1x", "2x", "3x" };
            string[] hints =
            {
                "Pause the simulation",
                "Normal speed",
                "Three times speed",
                "Nine times speed"
            };

            float width = 36f * UiTheme.Scale;
            for (int i = 0; i < labels.Length; i++)
            {
                int speed = i;
                UiButton button = UiTheme.CreateButton("Speed " + i, parent, labels[i], hints[i],
                    () => { if (SpeedRequested != null) SpeedRequested(speed); });

                UiTheme.Anchor(button.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                    new Vector2(1f, 0.5f),
                    new Vector2(-UiTheme.Pad - (labels.Length - 1 - i) * (width + 3f * UiTheme.Scale), 0f),
                    new Vector2(width, 26f * UiTheme.Scale));

                button.AccessibleDescription = hints[i];
                _speedButtons.Add(button);
            }

            _overlayButton = UiTheme.CreateButton("Overlays", parent, "Overlays", "Show a data view over the map", () =>
            {
                if (OverlayMenuRequested != null) OverlayMenuRequested();
            });
            UiTheme.Anchor(_overlayButton.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(1f, 0.5f),
                new Vector2(-UiTheme.Pad - 4f * (width + 3f * UiTheme.Scale) - 10f * UiTheme.Scale, 0f),
                new Vector2(90f * UiTheme.Scale, 26f * UiTheme.Scale));
            _overlayButton.AccessibleDescription = "Opens the data overlay wheel: zones, power, water, pollution and more.";
        }

        private void Update()
        {
            _refreshTimer -= Time.unscaledDeltaTime;
            if (_refreshTimer > 0f) return;
            _refreshTimer = 0.2f;
            Refresh();
        }

        /// <summary>Pulls fresh numbers out of the simulation. Called a few times a second.</summary>
        public void Refresh()
        {
            if (Economy != null)
            {
                _funds.text = FormatMoney(Economy.Funds);
                _funds.color = Economy.Funds < 0 ? UiTheme.DangerColor : UiTheme.TextColor;

                float net = Economy.LastNet;
                _fundsDelta.text = (net >= 0f ? "+" : "") + Mathf.RoundToInt(net) + "/day";
                _fundsDelta.color = net >= 0f ? UiTheme.PositiveColor : UiTheme.DangerColor;
            }

            if (Clock != null)
            {
                _date.text = Clock.Describe();
                _clock.text = Clock.DescribeClock();

                for (int i = 0; i < _speedButtons.Count; i++)
                {
                    _speedButtons[i].IsActive = Clock.SpeedIndex == i;
                    _speedButtons[i].RefreshVisual();
                }
            }

            if (Weather != null)
                _weather.text = Weather.Describe();

            if (Population != null)
            {
                _population.text = string.Format("{0:n0} people", Population.Population);

                int happy = Mathf.RoundToInt(Population.Happiness * 100f);
                _happiness.text = "Mood " + happy + "%";
                _happiness.color = happy >= 70 ? UiTheme.PositiveColor
                                 : (happy >= 45 ? UiTheme.WarningColor : UiTheme.DangerColor);

                string complaint = Population.BiggestComplaint();
                _complaint.text = string.IsNullOrEmpty(complaint)
                    ? string.Empty
                    : "Biggest problem: " + complaint.ToLowerInvariant();

                float foodDays = Population.FoodConsumedPerDay <= 0.01f
                    ? 1f
                    : Mathf.Clamp01(Population.FoodStores / (Population.FoodConsumedPerDay * 30f));
                SetMeter(_foodBar, _foodText, "Food", foodDays);
            }

            if (Utilities != null)
            {
                SetMeter(_powerBar, _powerText, "Power", Utilities.PowerBalance);
                SetMeter(_waterBar, _waterText, "Water", Utilities.WaterBalance);
                SetMeter(_sewageBar, _sewageText, "Sewage", Utilities.SewageBalance);
            }

            if (Population != null)
            {
                SetVerticalBar(_demandResidential, Population.ResidentialDemand);
                SetVerticalBar(_demandCommercial, Population.CommercialDemand);
                SetVerticalBar(_demandIndustrial, Population.IndustrialDemand);
            }

            if (Xp != null)
            {
                _levelText.text = string.Format("Level {0} - {1}", Xp.Level, Xp.LevelTitle());
                SetHorizontalBar(_levelBar, Xp.LevelProgress);
            }
        }

        private void SetMeter(Image bar, Text text, string label, float value01)
        {
            if (bar == null) return;

            SetHorizontalBar(bar, value01);
            int percent = Mathf.RoundToInt(Mathf.Clamp01(value01) * 100f);

            if (text != null) text.text = label + " " + percent + "%";

            Color color = percent >= 85 ? UiTheme.PositiveColor
                        : (percent >= 55 ? UiTheme.WarningColor : UiTheme.DangerColor);
            bar.color = color;
            if (text != null) text.color = percent >= 55 ? UiTheme.DimTextColor : UiTheme.DangerColor;
        }

        private static void SetHorizontalBar(Image bar, float value01)
        {
            if (bar == null) return;
            RectTransform parent = bar.rectTransform.parent as RectTransform;
            if (parent == null) return;
            bar.rectTransform.sizeDelta = new Vector2(parent.rect.width * Mathf.Clamp01(value01), 0f);
        }

        private static void SetVerticalBar(Image bar, float value01)
        {
            if (bar == null) return;
            RectTransform parent = bar.rectTransform.parent as RectTransform;
            if (parent == null) return;
            bar.rectTransform.sizeDelta = new Vector2(0f, parent.rect.height * Mathf.Clamp01(value01));
        }

        private static string FormatMoney(int amount)
        {
            if (Mathf.Abs(amount) >= 1000000) return string.Format("{0:0.00}M cr", amount / 1000000f);
            if (Mathf.Abs(amount) >= 10000) return string.Format("{0:0.0}k cr", amount / 1000f);
            return amount.ToString("n0") + " cr";
        }

        /// <summary>Spoken summary of the city, bound to a key for screen-reader players.</summary>
        public string SpokenSummary()
        {
            var sb = new System.Text.StringBuilder();
            if (Clock != null) sb.Append(Clock.Describe()).Append(". ");
            if (Weather != null) sb.Append(Weather.Describe()).Append(". ");
            if (Population != null)
            {
                sb.Append(Population.Population).Append(" residents. ");
                sb.Append("Mood ").Append(Mathf.RoundToInt(Population.Happiness * 100f)).Append(" percent. ");
            }
            if (Economy != null)
            {
                sb.Append(Economy.Funds).Append(" credits, ");
                sb.Append(Mathf.RoundToInt(Economy.LastNet)).Append(" per day. ");
            }
            if (Utilities != null)
            {
                sb.Append("Power ").Append(Mathf.RoundToInt(Utilities.PowerBalance * 100f)).Append(" percent, ");
                sb.Append("water ").Append(Mathf.RoundToInt(Utilities.WaterBalance * 100f)).Append(" percent. ");
            }
            if (Population != null)
            {
                string complaint = Population.BiggestComplaint();
                if (!string.IsNullOrEmpty(complaint)) sb.Append("Biggest problem: ").Append(complaint).Append('.');
            }
            return sb.ToString();
        }
    }
}
