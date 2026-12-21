using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>
    /// The SimCity-style bar along the bottom.
    ///
    /// Categories on the bottom row, the contents of the open category on the row above. It is
    /// the deliberate counterpart to the radial wheel: the wheel is fast and gestural for the
    /// tools you use constantly, the bar is exhaustive and browsable for everything else, and
    /// both drive the same tool state. Players who cannot use a flick gesture lose nothing.
    /// </summary>
    public sealed class BuildToolbar : MonoBehaviour
    {
        private RectTransform _root;
        private RectTransform _categoryRow;
        private RectTransform _itemRow;
        private Image _itemPanel;
        private Text _statusText;

        private readonly List<UiButton> _categoryButtons = new List<UiButton>();
        private readonly List<UiButton> _itemButtons = new List<UiButton>();
        private readonly List<BuildCategory> _categories = new List<BuildCategory>();

        private BuildCategory _openCategory = BuildCategory.Zoning;
        private bool _itemRowVisible;

        /// <summary>Current player level, used to grey out what is not unlocked.</summary>
        public System.Func<int> PlayerLevel;

        /// <summary>Current funds, used to grey out what cannot be afforded.</summary>
        public System.Func<int> Funds;

        /// <summary>Raised when the player picks a tool.</summary>
        public event System.Action<BuildingDef> ToolSelected;

        public string ActiveToolId { get; private set; }

        public void Build(Transform canvas)
        {
            _root = UiTheme.CreateRect("BuildToolbar", canvas);
            UiTheme.Anchor(_root, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0.5f, 0f),
                Vector2.zero, new Vector2(0f, 112f * UiTheme.Scale));

            // ---- Category row ---------------------------------------------------
            Image bar = UiTheme.CreateBorderedPanel("Bar", _root, UiTheme.PanelColor, UiTheme.EdgeColor);
            UiTheme.Anchor(bar.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0.5f, 0f),
                Vector2.zero, new Vector2(0f, 56f * UiTheme.Scale));

            _categoryRow = UiTheme.CreateRect("Categories", bar.transform);
            UiTheme.Stretch(_categoryRow, UiTheme.Pad * 0.5f);

            // ---- Item row, which slides up above the bar ------------------------------
            _itemPanel = UiTheme.CreateBorderedPanel("ItemPanel", _root, UiTheme.PanelRaisedColor, UiTheme.EdgeColor);
            UiTheme.Anchor(_itemPanel.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0.5f, 0f),
                new Vector2(0f, 56f * UiTheme.Scale), new Vector2(0f, 56f * UiTheme.Scale));

            _itemRow = UiTheme.CreateRect("Items", _itemPanel.transform);
            UiTheme.Stretch(_itemRow, UiTheme.Pad * 0.5f);

            _statusText = UiTheme.CreateText("Status", _root, "", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(_statusText.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 0f),
                new Vector2(UiTheme.Pad, 114f * UiTheme.Scale), new Vector2(-UiTheme.Pad * 2f, 20f * UiTheme.Scale));

            BuildCategories();
            SetItemRowVisible(false);
            OpenCategory(BuildCategory.Zoning);
        }

        private void BuildCategories()
        {
            _categories.Clear();
            _categories.Add(BuildCategory.Zoning);
            _categories.Add(BuildCategory.Roads);
            _categories.Add(BuildCategory.Farming);
            _categories.Add(BuildCategory.Power);
            _categories.Add(BuildCategory.WaterWorks);
            _categories.Add(BuildCategory.Services);
            _categories.Add(BuildCategory.Education);
            _categories.Add(BuildCategory.Leisure);
            _categories.Add(BuildCategory.Transport);
            _categories.Add(BuildCategory.Industry);
            _categories.Add(BuildCategory.Terraform);
            _categories.Add(BuildCategory.Demolish);

            for (int i = 0; i < _categories.Count; i++)
            {
                // Captured in a local so the closure does not see the loop variable.
                BuildCategory category = _categories[i];
                UiButton button = UiTheme.CreateButton("Cat " + category, _categoryRow,
                    CategoryName(category), CategoryHint(category), () => OpenCategory(category));

                button.AccessibleDescription = CategoryHint(category) + ". Opens the " + CategoryName(category).ToLowerInvariant() + " tools.";

                _categoryButtons.Add(button);
            }

            LayoutRow(_categoryRow, _categoryButtons);
        }

        public static string CategoryName(BuildCategory category)
        {
            switch (category)
            {
                case BuildCategory.Zoning: return "Zones";
                case BuildCategory.Roads: return "Roads";
                case BuildCategory.Farming: return "Farming";
                case BuildCategory.Power: return "Power";
                case BuildCategory.WaterWorks: return "Water";
                case BuildCategory.Services: return "Services";
                case BuildCategory.Education: return "Education";
                case BuildCategory.Leisure: return "Leisure";
                case BuildCategory.Transport: return "Transport";
                case BuildCategory.Industry: return "Industry";
                case BuildCategory.Terraform: return "Terrain";
                default: return "Demolish";
            }
        }

        private static string CategoryHint(BuildCategory category)
        {
            switch (category)
            {
                case BuildCategory.Zoning: return "Paint what land is for. Buildings grow on their own.";
                case BuildCategory.Roads: return "Streets, avenues, highways and bridges.";
                case BuildCategory.Farming: return "Farmhouses, barns, irrigation and the crops themselves.";
                case BuildCategory.Power: return "Generate electricity and extend the grid.";
                case BuildCategory.WaterWorks: return "Draw, store and treat water; deal with sewage.";
                case BuildCategory.Services: return "Police, fire, health and civic buildings.";
                case BuildCategory.Education: return "Schools, libraries and the university.";
                case BuildCategory.Leisure: return "Parks, plazas and the stadium.";
                case BuildCategory.Transport: return "Buses, docks, runways and the airport.";
                case BuildCategory.Industry: return "Workshops, factories and heavy industry.";
                case BuildCategory.Terraform: return "Raise, lower and level the ground; plant trees.";
                default: return "Clear buildings, roads and zoning.";
            }
        }

        public void OpenCategory(BuildCategory category)
        {
            bool sameCategory = _openCategory == category && _itemRowVisible;
            _openCategory = category;

            for (int i = 0; i < _categoryButtons.Count; i++)
            {
                _categoryButtons[i].IsActive = _categories[i] == category && !sameCategory;
                _categoryButtons[i].RefreshVisual();
            }

            if (sameCategory)
            {
                // Clicking the open category again closes the drawer.
                SetItemRowVisible(false);
                Announcer.Say(CategoryName(category) + " closed", AnnouncePriority.Polite);
                return;
            }

            BuildItems(category);
            SetItemRowVisible(true);
            Announcer.Say(CategoryName(category) + ". " + _itemButtons.Count + " tools.", AnnouncePriority.Normal);
        }

        private void BuildItems(BuildCategory category)
        {
            for (int i = 0; i < _itemButtons.Count; i++)
                if (_itemButtons[i] != null) Destroy(_itemButtons[i].gameObject);
            _itemButtons.Clear();

            int level = PlayerLevel != null ? PlayerLevel() : 99;
            int funds = Funds != null ? Funds() : int.MaxValue;

            List<BuildingDef> defs = BuildingDatabase.InCategory(category);

            for (int i = 0; i < defs.Count; i++)
            {
                BuildingDef def = defs[i];
                bool unlocked = def.RequiredLevel <= level;

                string label = def.DisplayName;
                string tooltip = def.Description;
                if (!unlocked) tooltip = "Unlocks at level " + def.RequiredLevel + ". " + tooltip;

                UiButton button = UiTheme.CreateButton("Item " + def.Id, _itemRow, label, tooltip,
                    () => SelectTool(def));

                button.IsEnabled = unlocked;
                button.RequiresHold = category == BuildCategory.Demolish;
                button.IsActive = ActiveToolId == def.Id;

                string accessible = def.Description;
                if (def.Cost > 0) accessible += " Costs " + def.Cost + " credits.";
                if (def.SizeX > 1 || def.SizeZ > 1) accessible += " Takes " + def.SizeX + " by " + def.SizeZ + " tiles.";
                if (!unlocked) accessible += " Locked until level " + def.RequiredLevel + ".";
                else if (def.Cost > funds) accessible += " You cannot currently afford it.";
                button.AccessibleDescription = accessible;

                _itemButtons.Add(button);
            }

            LayoutRow(_itemRow, _itemButtons);
        }

        /// <summary>Spreads buttons evenly across a row, shrinking them to fit.</summary>
        private void LayoutRow(RectTransform row, List<UiButton> buttons)
        {
            if (buttons.Count == 0) return;

            float available = Screen.width - UiTheme.Pad * 2f;
            float spacing = 4f * UiTheme.Scale;
            float width = Mathf.Min(140f * UiTheme.Scale,
                (available - spacing * (buttons.Count - 1)) / buttons.Count);

            float totalWidth = width * buttons.Count + spacing * (buttons.Count - 1);
            float x = -totalWidth * 0.5f + width * 0.5f;

            for (int i = 0; i < buttons.Count; i++)
            {
                RectTransform rect = buttons[i].transform as RectTransform;
                UiTheme.Anchor(rect, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                    new Vector2(x, 0f), new Vector2(width, UiTheme.ButtonHeight));
                x += width + spacing;
            }
        }

        private void SetItemRowVisible(bool visible)
        {
            _itemRowVisible = visible;
            _itemPanel.gameObject.SetActive(visible);
        }

        public void SelectTool(BuildingDef def)
        {
            if (def == null) return;

            int level = PlayerLevel != null ? PlayerLevel() : 99;
            if (def.RequiredLevel > level)
            {
                Announcer.Say(def.DisplayName + " unlocks at level " + def.RequiredLevel, AnnouncePriority.Assertive);
                return;
            }

            ActiveToolId = def.Id;

            for (int i = 0; i < _itemButtons.Count; i++)
                _itemButtons[i].RefreshVisual();

            BuildItems(_openCategory);

            SetStatus(def.DisplayName + " selected. " + def.Description);
            if (ToolSelected != null) ToolSelected(def);
        }

        public void ClearTool()
        {
            ActiveToolId = null;
            BuildItems(_openCategory);
            SetStatus("No tool selected. Right-click or press Escape to cancel at any time.");
            if (ToolSelected != null) ToolSelected(null);
        }

        public void SetStatus(string text)
        {
            if (_statusText != null) _statusText.text = text;
        }

        /// <summary>Refreshes affordability and unlocks, called when funds or level change.</summary>
        public void Refresh()
        {
            if (_itemRowVisible) BuildItems(_openCategory);
        }

        public float HeightPixels
        {
            get { return (_itemRowVisible ? 112f : 56f) * UiTheme.Scale; }
        }
    }
}
