using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Persistence;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>
    /// The save and load screen: five manual slots and the three rotating autosaves.
    ///
    /// Each row names the city, when it was saved and how far along it was, because a list of
    /// "Slot 1, Slot 2, Slot 3" tells the player nothing. Overwriting and deleting both use
    /// hold-to-confirm when the player has that turned on, since they are the two irreversible
    /// actions in the game.
    /// </summary>
    public sealed class SaveLoadPanel : MonoBehaviour
    {
        private RectTransform _root;
        private RectTransform _content;
        private Text _title;
        private Text _footer;
        private float _nextY;

        public SaveSystem Saves;
        public AudioDirector Audio;

        public bool IsOpen { get; private set; }

        public void Build(Transform canvas)
        {
            Image panel = UiTheme.CreateBorderedPanel("SaveLoadPanel", canvas, UiTheme.PanelColor, UiTheme.EdgeColor);
            _root = panel.rectTransform;
            UiTheme.Anchor(_root, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                Vector2.zero, new Vector2(640f * UiTheme.Scale, 540f * UiTheme.Scale));

            _title = UiTheme.CreateText("Title", _root, "Save and load", UiTheme.FontTitle,
                UiTheme.TextColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(_title.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(UiTheme.Pad * 2f, -UiTheme.Pad * 2f),
                new Vector2(-UiTheme.Pad * 4f, 34f * UiTheme.Scale));

            UiButton close = UiTheme.CreateButton("Close", _root, "Close", "Return to the city", Hide);
            UiTheme.Anchor(close.transform as RectTransform, new Vector2(1f, 1f), new Vector2(1f, 1f), new Vector2(1f, 1f),
                new Vector2(-UiTheme.Pad, -UiTheme.Pad), new Vector2(84f * UiTheme.Scale, 28f * UiTheme.Scale));

            _content = UiTheme.CreateRect("Content", _root);
            UiTheme.Anchor(_content, new Vector2(0f, 0f), new Vector2(1f, 1f), new Vector2(0.5f, 1f),
                new Vector2(0f, -54f * UiTheme.Scale),
                new Vector2(-UiTheme.Pad * 4f, -84f * UiTheme.Scale));

            _footer = UiTheme.CreateText("Footer", _root, "", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(_footer.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 0f),
                new Vector2(UiTheme.Pad * 2f, UiTheme.Pad), new Vector2(-UiTheme.Pad * 4f, 20f * UiTheme.Scale));

            _root.gameObject.SetActive(false);
        }

        private void Rebuild()
        {
            foreach (Transform child in _content) Destroy(child.gameObject);
            _nextY = 0f;

            if (Saves == null)
            {
                UiTheme.CreateText("None", _content, "Saving is unavailable.", UiTheme.FontBody,
                    UiTheme.DangerColor, TextAnchor.UpperLeft);
                return;
            }

            AddHeading("Save slots");
            SaveHeader[] manual = Saves.ListManualSlots();
            for (int i = 0; i < manual.Length; i++) AddSlotRow(i, manual[i], false);

            AddHeading("Autosaves");
            SaveHeader[] autos = Saves.ListAutosaves();
            for (int i = 0; i < autos.Length; i++) AddSlotRow(i, autos[i], true);

            _footer.text = "Saves live in " + SaveSystem.SaveDirectory
                         + "    -    F5 quick-saves, F9 quick-loads";
        }

        private void AddHeading(string text)
        {
            Text heading = UiTheme.CreateText("Heading", _content, text, UiTheme.FontLarge,
                UiTheme.AccentColor, TextAnchor.LowerLeft);
            UiTheme.Anchor(heading.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, 24f * UiTheme.Scale));
            _nextY += 26f * UiTheme.Scale;

            Image divider = UiTheme.CreateDivider("Divider", _content);
            UiTheme.Anchor(divider.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, Mathf.Max(1f, UiTheme.Scale)));
            _nextY += 8f * UiTheme.Scale;
        }

        /// <summary>
        /// One row: a description, then Load, then Save or Delete. Autosave rows offer Load only,
        /// because the whole point of an autosave is that the game owns it.
        /// </summary>
        private void AddSlotRow(int index, SaveHeader header, bool isAutosave)
        {
            bool occupied = header != null;

            RectTransform row = UiTheme.CreateRect("Row " + index, _content);
            UiTheme.Anchor(row, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, 44f * UiTheme.Scale));

            string label = isAutosave ? "Autosave " + (index + 1) : "Slot " + (index + 1);
            string line1 = occupied ? label + " - " + header.Describe() : label + " - empty";
            string line2 = occupied ? header.DescribeTime() : "nothing saved here yet";

            Text main = UiTheme.CreateText("Main", row, line1, UiTheme.FontBody,
                occupied ? UiTheme.TextColor : UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(main.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                Vector2.zero, new Vector2(-200f * UiTheme.Scale, 20f * UiTheme.Scale));

            Text sub = UiTheme.CreateText("Sub", row, line2, UiTheme.FontSmall,
                UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(sub.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -20f * UiTheme.Scale), new Vector2(-200f * UiTheme.Scale, 18f * UiTheme.Scale));

            float buttonWidth = 76f * UiTheme.Scale;

            UiButton load = UiTheme.CreateButton("Load " + index, row, "Load",
                occupied ? "Load " + header.CityName : "This slot is empty",
                () =>
                {
                    bool ok = isAutosave
                        ? LoadAutosave(index)
                        : Saves.LoadFromSlot(index);
                    if (ok) Hide();
                });
            UiTheme.Anchor(load.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(1f, 0.5f), new Vector2(-buttonWidth - 6f * UiTheme.Scale, 0f),
                new Vector2(buttonWidth, UiTheme.ButtonHeight));
            load.IsEnabled = occupied;
            load.AccessibleDescription = occupied
                ? "Loads " + header.CityName + ", saved " + header.DescribeTime()
                : "Empty slot, nothing to load";
            load.RefreshVisual();

            if (isAutosave)
            {
                // Nothing else to offer: the game writes these, the player only reads them.
                _nextY += 48f * UiTheme.Scale;
                return;
            }

            UiButton save = UiTheme.CreateButton("Save " + index, row, occupied ? "Overwrite" : "Save",
                occupied ? "Replace this save with the current city" : "Save the current city here",
                () =>
                {
                    if (Saves.SaveToSlot(index))
                    {
                        Announcer.Say("Saved to slot " + (index + 1), AnnouncePriority.Normal);
                        Rebuild();
                    }
                });
            UiTheme.Anchor(save.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(1f, 0.5f), new Vector2(-6f * UiTheme.Scale, 0f),
                new Vector2(buttonWidth + 20f * UiTheme.Scale, UiTheme.ButtonHeight));

            // Overwriting is destructive, so it honours hold-to-confirm.
            save.RequiresHold = occupied;
            save.AccessibleDescription = occupied
                ? "Overwrites " + header.CityName + " with the current city. This cannot be undone."
                : "Saves the current city into slot " + (index + 1);

            _nextY += 48f * UiTheme.Scale;
        }

        private bool LoadAutosave(int index)
        {
            // Goes through the same entry point as a manual slot, so it gets the same
            // map-size and format checks.
            return Saves != null && Saves.LoadFromPath(SaveSystem.AutosavePath(index));
        }

        public void Show()
        {
            IsOpen = true;
            _root.gameObject.SetActive(true);
            Rebuild();

            if (Audio != null) Audio.PlayUi(SoundId.UiConfirm);
            Announcer.Say("Save and load. Escape closes.", AnnouncePriority.Assertive);
        }

        public void Hide()
        {
            IsOpen = false;
            _root.gameObject.SetActive(false);
            if (Audio != null) Audio.PlayUi(SoundId.UiCancel);
        }

        public void Toggle()
        {
            if (IsOpen) Hide(); else Show();
        }
    }
}
