using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>
    /// The options screen, which is mostly the accessibility screen.
    ///
    /// It opens on the accessibility tab by default and leads with one-click presets, because
    /// the common failure of accessibility settings is not that they are missing but that a
    /// player has to know which six of thirty toggles they need. Pick "low vision" and the right
    /// six are set.
    /// </summary>
    public sealed class OptionsPanel : MonoBehaviour
    {
        private RectTransform _root;
        private RectTransform _content;
        private CanvasGroup _group;
        private Text _title;
        private float _nextY;

        public AudioDirector Audio;

        /// <summary>Set by the game so the options screen can offer a way back to the front end.</summary>
        public System.Action MainMenuRequested;

        private readonly List<UiButton> _toggleButtons = new List<UiButton>();
        private readonly List<System.Func<bool>> _toggleStates = new List<System.Func<bool>>();

        public bool IsOpen { get; private set; }

        public void Build(Transform canvas)
        {
            Image panel = UiTheme.CreateBorderedPanel("OptionsPanel", canvas, UiTheme.PanelColor, UiTheme.EdgeColor);
            _root = panel.rectTransform;
            UiTheme.Anchor(_root, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                Vector2.zero, new Vector2(620f * UiTheme.Scale, 620f * UiTheme.Scale));

            _group = panel.gameObject.AddComponent<CanvasGroup>();

            _title = UiTheme.CreateText("Title", _root, "Accessibility and options", UiTheme.FontTitle,
                UiTheme.TextColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(_title.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(UiTheme.Pad * 2f, -UiTheme.Pad * 2f),
                new Vector2(-UiTheme.Pad * 4f, 34f * UiTheme.Scale));

            UiButton close = UiTheme.CreateButton("Close", _root, "Close", "Return to the city", Hide);
            UiTheme.Anchor(close.transform as RectTransform, new Vector2(1f, 1f), new Vector2(1f, 1f), new Vector2(1f, 1f),
                new Vector2(-UiTheme.Pad, -UiTheme.Pad), new Vector2(84f * UiTheme.Scale, 28f * UiTheme.Scale));

            UiButton menu = UiTheme.CreateButton("MainMenu", _root, "Main menu",
                "Back to the title screen. The city keeps running.",
                () =>
                {
                    Hide();
                    if (MainMenuRequested != null) MainMenuRequested();
                });
            UiTheme.Anchor(menu.transform as RectTransform, new Vector2(1f, 1f), new Vector2(1f, 1f), new Vector2(1f, 1f),
                new Vector2(-UiTheme.Pad - 90f * UiTheme.Scale, -UiTheme.Pad),
                new Vector2(104f * UiTheme.Scale, 28f * UiTheme.Scale));

            _content = UiTheme.CreateRect("Content", _root);
            UiTheme.Anchor(_content, new Vector2(0f, 0f), new Vector2(1f, 1f), new Vector2(0.5f, 1f),
                new Vector2(0f, -54f * UiTheme.Scale),
                new Vector2(-UiTheme.Pad * 4f, -62f * UiTheme.Scale));

            BuildContent();
            _root.gameObject.SetActive(false);
        }

        private void BuildContent()
        {
            _nextY = 0f;

            AddHeading("Quick presets");
            AddPresetRow();

            AddHeading("Vision");
            AddCycle("Colour vision mode", () => AccessibilitySettings.Instance.ColorMode.ToString(),
                "Remaps zone and overlay colours so they stay distinguishable.",
                () =>
                {
                    var settings = AccessibilitySettings.Instance;
                    settings.ColorMode = (ColorVisionMode)(((int)settings.ColorMode + 1) % 5);
                });

            AddSlider("Interface size", () => AccessibilitySettings.Instance.UiScale, 0.8f, 2.0f, 0.1f,
                "Scales every panel, button and icon.",
                v => AccessibilitySettings.Instance.UiScale = v);

            AddSlider("Text size", () => AccessibilitySettings.Instance.FontScale, 0.8f, 2.2f, 0.1f,
                "Scales text on top of the interface size.",
                v => AccessibilitySettings.Instance.FontScale = v);

            AddToggle("High contrast interface", () => AccessibilitySettings.Instance.HighContrastUi,
                "Solid backgrounds, thicker borders and outlined text.",
                () => AccessibilitySettings.Instance.HighContrastUi = !AccessibilitySettings.Instance.HighContrastUi);

            AddToggle("Patterned overlays", () => AccessibilitySettings.Instance.OverlayPatterns,
                "Adds stripe patterns to data overlays so they differ by texture as well as colour.",
                () => AccessibilitySettings.Instance.OverlayPatterns = !AccessibilitySettings.Instance.OverlayPatterns);

            AddToggle("Always show focus ring", () => AccessibilitySettings.Instance.AlwaysShowFocusRing,
                "Keeps a bright outline on whatever the keyboard or gamepad has selected.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.AlwaysShowFocusRing = !s.AlwaysShowFocusRing;
                    s.NotifyChanged();
                });

            AddToggle("Large cursor", () => AccessibilitySettings.Instance.LargeCursor,
                "Bigger pointer and a crosshair at the build cursor.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.LargeCursor = !s.LargeCursor;
                    s.NotifyChanged();
                });

            AddHeading("Motion and input");
            AddToggle("Reduce motion", () => AccessibilitySettings.Instance.ReduceMotion,
                "Stops camera sway, UI bounce, flame flicker and vehicle bounce.",
                () => AccessibilitySettings.Instance.ReduceMotion = !AccessibilitySettings.Instance.ReduceMotion);

            AddToggle("No flashing", () => AccessibilitySettings.Instance.NoFlashing,
                "Removes lightning flashes entirely.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.NoFlashing = !s.NoFlashing;
                    s.NotifyChanged();
                });

            AddToggle("Sticky menus", () => AccessibilitySettings.Instance.StickyMenus,
                "The build wheel stays open on a click instead of needing the button held.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.StickyMenus = !s.StickyMenus;
                    s.NotifyChanged();
                });

            AddSlider("Wheel time scale", () => AccessibilitySettings.Instance.RadialTimeScale, 0f, 1f, 0.05f,
                "How fast the game runs while the build wheel is open. Zero freezes it.",
                v => { AccessibilitySettings.Instance.RadialTimeScale = v; AccessibilitySettings.Instance.NotifyChanged(); });

            AddSlider("Hold to confirm", () => AccessibilitySettings.Instance.HoldToConfirmSeconds, 0f, 2f, 0.1f,
                "Seconds a demolish button must be held. Zero means a single click.",
                v => { AccessibilitySettings.Instance.HoldToConfirmSeconds = v; AccessibilitySettings.Instance.NotifyChanged(); });

            AddSlider("Camera speed", () => AccessibilitySettings.Instance.CameraSpeedScale, 0.3f, 2f, 0.1f,
                "Multiplies panning and rotation speed.",
                v => { AccessibilitySettings.Instance.CameraSpeedScale = v; AccessibilitySettings.Instance.NotifyChanged(); });

            AddHeading("Sound and text");
            AddToggle("Sound captions", () => AccessibilitySettings.Instance.SoundCaptions,
                "Shows text for sirens, thunder and alarms, with the direction they came from.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.SoundCaptions = !s.SoundCaptions;
                    s.NotifyChanged();
                });

            AddToggle("Spoken announcements", () => AccessibilitySettings.Instance.ScreenReaderAnnouncements,
                "Describes what the cursor is over and what just happened, as on-screen text.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.ScreenReaderAnnouncements = !s.ScreenReaderAnnouncements;
                    s.NotifyChanged();
                });

            AddToggle("Mono audio", () => AccessibilitySettings.Instance.MonoAudio,
                "Centres all sound, for hearing in one ear.",
                () => AccessibilitySettings.Instance.MonoAudio = !AccessibilitySettings.Instance.MonoAudio);

            AddHeading("Assists");
            AddToggle("Pause on warnings", () => AccessibilitySettings.Instance.PauseOnAlert,
                "Stops time whenever something needs attention.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.PauseOnAlert = !s.PauseOnAlert;
                    s.NotifyChanged();
                });

            AddToggle("Strong cursor snap", () => AccessibilitySettings.Instance.StrongCursorSnap,
                "Snaps the build cursor firmly to the grid, easing fine aiming.",
                () =>
                {
                    var s = AccessibilitySettings.Instance;
                    s.StrongCursorSnap = !s.StrongCursorSnap;
                    s.NotifyChanged();
                });
        }

        private void AddHeading(string text)
        {
            _nextY += 10f * UiTheme.Scale;

            Text heading = UiTheme.CreateText("Heading", _content, text, UiTheme.FontLarge, UiTheme.AccentColor, TextAnchor.LowerLeft);
            UiTheme.Anchor(heading.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, 26f * UiTheme.Scale));
            _nextY += 28f * UiTheme.Scale;

            Image divider = UiTheme.CreateDivider("Divider", _content);
            UiTheme.Anchor(divider.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, Mathf.Max(1f, UiTheme.Scale)));
            _nextY += 8f * UiTheme.Scale;
        }

        private void AddPresetRow()
        {
            string[] ids = { "low_vision", "colour_blind", "motor", "photosensitive", "hearing", "reset" };
            string[] labels = { "Low vision", "Colour blind", "One-handed", "No flashing", "Deaf or HoH", "Reset" };

            float width = 96f * UiTheme.Scale;
            float spacing = 4f * UiTheme.Scale;

            for (int i = 0; i < ids.Length; i++)
            {
                string preset = ids[i];
                UiButton button = UiTheme.CreateButton("Preset " + preset, _content, labels[i],
                    "Applies a set of settings suited to " + labels[i].ToLowerInvariant() + " players.",
                    () =>
                    {
                        AccessibilitySettings.Instance.ApplyPreset(preset);
                        Announcer.Say(preset == "reset" ? "Settings reset" : "Preset applied", AnnouncePriority.Normal);
                        Rebuild();
                    });

                UiTheme.Anchor(button.transform as RectTransform, new Vector2(0f, 1f), new Vector2(0f, 1f), new Vector2(0f, 1f),
                    new Vector2(i % 3 * (width + spacing), -_nextY - (i / 3) * (UiTheme.ButtonHeight + spacing)),
                    new Vector2(width, UiTheme.ButtonHeight));
            }

            _nextY += (UiTheme.ButtonHeight + spacing) * 2f + 6f * UiTheme.Scale;
        }

        private void AddToggle(string label, System.Func<bool> getter, string description, System.Action toggle)
        {
            UiButton button = UiTheme.CreateButton("Toggle " + label, _content, Format(label, getter()), description,
                () =>
                {
                    toggle();
                    Announcer.Say(label + " " + (getter() ? "on" : "off"), AnnouncePriority.Normal);
                    Rebuild();
                });

            UiTheme.Anchor(button.transform as RectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, UiTheme.ButtonHeight));
            button.Label.alignment = TextAnchor.MiddleLeft;
            button.AccessibleDescription = description;

            _toggleButtons.Add(button);
            _toggleStates.Add(getter);

            _nextY += UiTheme.ButtonHeight + 3f * UiTheme.Scale;
        }

        private static string Format(string label, bool value)
        {
            return (value ? "  [x]  " : "  [ ]  ") + label;
        }

        private void AddSlider(string label, System.Func<float> getter, float min, float max, float step, string description, System.Action<float> setter)
        {
            RectTransform row = UiTheme.CreateRect("Slider " + label, _content);
            UiTheme.Anchor(row, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, UiTheme.ButtonHeight));

            Text text = UiTheme.CreateText("Label", row, label + ": " + getter().ToString("0.0"),
                UiTheme.FontBody, UiTheme.TextColor, TextAnchor.MiddleLeft);
            UiTheme.Anchor(text.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 1f), new Vector2(0f, 0.5f),
                new Vector2(0f, 0f), new Vector2(-150f * UiTheme.Scale, 0f));

            UiButton minus = UiTheme.CreateButton("Minus", row, "-", "Decrease " + label.ToLowerInvariant(), () =>
            {
                setter(Mathf.Clamp(getter() - step, min, max));
                Announcer.Say(label + " " + getter().ToString("0.0"), AnnouncePriority.Normal);
                Rebuild();
            });
            UiTheme.Anchor(minus.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(-44f * UiTheme.Scale, 0f), new Vector2(34f * UiTheme.Scale, UiTheme.ButtonHeight * 0.85f));

            UiButton plus = UiTheme.CreateButton("Plus", row, "+", "Increase " + label.ToLowerInvariant(), () =>
            {
                setter(Mathf.Clamp(getter() + step, min, max));
                Announcer.Say(label + " " + getter().ToString("0.0"), AnnouncePriority.Normal);
                Rebuild();
            });
            UiTheme.Anchor(plus.transform as RectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                new Vector2(-6f * UiTheme.Scale, 0f), new Vector2(34f * UiTheme.Scale, UiTheme.ButtonHeight * 0.85f));

            _nextY += UiTheme.ButtonHeight + 3f * UiTheme.Scale;
        }

        private void AddCycle(string label, System.Func<string> getter, string description, System.Action next)
        {
            UiButton button = UiTheme.CreateButton("Cycle " + label, _content, label + ": " + getter(), description, () =>
            {
                next();
                Announcer.Say(label + " set to " + getter(), AnnouncePriority.Normal);
                Rebuild();
            });

            UiTheme.Anchor(button.transform as RectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, -_nextY), new Vector2(0f, UiTheme.ButtonHeight));
            button.Label.alignment = TextAnchor.MiddleLeft;
            button.AccessibleDescription = description;

            _nextY += UiTheme.ButtonHeight + 3f * UiTheme.Scale;
        }

        /// <summary>
        /// Rebuilds the whole panel. Changing the UI scale resizes every control, so it is
        /// simpler and more reliable to throw it away and lay it out again.
        /// </summary>
        private void Rebuild()
        {
            _toggleButtons.Clear();
            _toggleStates.Clear();

            foreach (Transform child in _content)
                Destroy(child.gameObject);

            BuildContent();
        }

        public void Show()
        {
            IsOpen = true;
            _root.gameObject.SetActive(true);
            Rebuild();
            if (Audio != null) Audio.PlayUi(SoundId.UiConfirm);
            Announcer.Say("Options open. Press Escape to close.", AnnouncePriority.Assertive);
        }

        public void Hide()
        {
            IsOpen = false;
            _root.gameObject.SetActive(false);
            AccessibilitySettings.Instance.Save();
            if (Audio != null) Audio.PlayUi(SoundId.UiCancel);
            Announcer.Say("Options closed", AnnouncePriority.Polite);
        }

        public void Toggle()
        {
            if (IsOpen) Hide(); else Show();
        }
    }
}
