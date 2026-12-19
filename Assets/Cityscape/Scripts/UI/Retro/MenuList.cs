using System.Collections.Generic;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Util;

namespace Cityscape.UI.Retro
{
    /// <summary>One row of a retro menu.</summary>
    public sealed class MenuEntry
    {
        public string Label;
        public string Help;
        public System.Action Activate;

        /// <summary>Optional value shown to the right, for settings-style rows.</summary>
        public System.Func<string> Value;

        /// <summary>Left and right adjust the value, for rows that have one.</summary>
        public System.Action<int> Adjust;

        public System.Func<bool> Enabled;
    }

    /// <summary>
    /// A keyboard-first vertical menu with a blinking selector, as the era did them.
    ///
    /// Mouse works too, but the arrangement assumes the keyboard: the selector is always
    /// visible, moving it is what makes the sound, and nothing depends on hovering. That is a
    /// period-correct choice that also happens to be the most accessible one.
    /// </summary>
    public sealed class MenuList : MonoBehaviour
    {
        private readonly List<MenuEntry> _entries = new List<MenuEntry>();
        private readonly List<Image> _labels = new List<Image>();
        private readonly List<Image> _values = new List<Image>();
        private readonly List<string> _renderedLabels = new List<string>();
        private readonly List<string> _renderedValues = new List<string>();

        private RectTransform _root;
        private int _selected;
        private float _blinkTimer;
        private bool _blinkOn = true;

        public AudioDirector Audio;

        /// <summary>Vertical gap between rows, before the UI scale is applied.</summary>
        public float RowSpacing = 48f;

        /// <summary>Raised when the selection moves, for the help line.</summary>
        public event System.Action<MenuEntry> SelectionChanged;

        public int SelectedIndex { get { return _selected; } }
        public MenuEntry Selected
        {
            get { return (_selected >= 0 && _selected < _entries.Count) ? _entries[_selected] : null; }
        }

        public void Build(Transform parent)
        {
            _root = UiTheme.CreateRect("MenuList", parent);
            UiTheme.Anchor(_root, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                Vector2.zero, new Vector2(600f, 400f));
        }

        public void SetEntries(List<MenuEntry> entries, int selectIndex = 0)
        {
            _entries.Clear();
            _entries.AddRange(entries);

            foreach (Transform child in _root) Destroy(child.gameObject);
            _labels.Clear();
            _values.Clear();
            _renderedLabels.Clear();
            _renderedValues.Clear();

            float spacing = RowSpacing * RetroTheme.Scale;
            float top = (_entries.Count - 1) * spacing * 0.5f;

            for (int i = 0; i < _entries.Count; i++)
            {
                Image label = RetroTheme.CreateLabel(_root, "Row " + i, " ", RetroTheme.MenuStyle(false));
                UiTheme.Anchor(label.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                    new Vector2(0.5f, 0.5f), new Vector2(0f, top - i * spacing), label.rectTransform.sizeDelta);
                _labels.Add(label);
                _renderedLabels.Add(null);

                Image value = null;
                if (_entries[i].Value != null)
                {
                    value = RetroTheme.CreateLabel(_root, "Value " + i, " ", RetroTheme.ValueStyle(RetroTheme.NeonCyan));
                    UiTheme.Anchor(value.rectTransform, new Vector2(1f, 0.5f), new Vector2(1f, 0.5f),
                        new Vector2(1f, 0.5f), new Vector2(0f, top - i * spacing), value.rectTransform.sizeDelta);
                }
                _values.Add(value);
                _renderedValues.Add(null);
            }

            _selected = Mathf.Clamp(selectIndex, 0, Mathf.Max(0, _entries.Count - 1));
            Refresh(true);
            AnnounceSelection();
        }

        /// <summary>Redraws rows whose text or selection state has changed.</summary>
        public void Refresh(bool force = false)
        {
            for (int i = 0; i < _entries.Count; i++)
            {
                MenuEntry entry = _entries[i];
                bool selected = i == _selected;
                bool enabled = entry.Enabled == null || entry.Enabled();

                string text = selected
                    ? (_blinkOn ? "> " + entry.Label + " <" : "  " + entry.Label + "  ")
                    : "  " + entry.Label + "  ";

                if (!enabled) text = "  " + entry.Label + "  ";

                if (force || _renderedLabels[i] != text)
                {
                    _renderedLabels[i] = text;
                    PixelFont.Style style = RetroTheme.MenuStyle(selected && enabled);
                    if (!enabled)
                    {
                        style.FillTop = RetroTheme.TextDim;
                        style.FillBottom = RetroTheme.TextDim;
                        style.MidPoint = -1f;
                        style.Glow = new Color(0f, 0f, 0f, 0f);
                        style.GlowRadius = 0;
                    }
                    RetroTheme.SetLabel(_labels[i], text, style);
                }

                if (_values[i] != null && entry.Value != null)
                {
                    string value = "< " + entry.Value() + " >";
                    if (force || _renderedValues[i] != value)
                    {
                        _renderedValues[i] = value;
                        RetroTheme.SetLabel(_values[i], value,
                            RetroTheme.ValueStyle(selected ? RetroTheme.Amber : RetroTheme.NeonCyan));
                    }
                }
            }
        }

        private void Update()
        {
            // The selector blinks, which is both period-correct and a second, non-colour cue to
            // where the selection is.
            if (!AccessibilitySettings.Instance.ReduceMotion)
            {
                _blinkTimer += Time.unscaledDeltaTime;
                if (_blinkTimer >= 0.4f)
                {
                    _blinkTimer = 0f;
                    _blinkOn = !_blinkOn;
                    Refresh();
                }
            }
            else if (!_blinkOn)
            {
                _blinkOn = true;
                Refresh();
            }
        }

        // ---- Navigation -----------------------------------------------------------

        public void Move(int delta)
        {
            if (_entries.Count == 0) return;

            int next = _selected;
            for (int attempt = 0; attempt < _entries.Count; attempt++)
            {
                next = (int)Mathf.Repeat(next + delta, _entries.Count);
                MenuEntry candidate = _entries[next];
                if (candidate.Enabled == null || candidate.Enabled()) break;
            }

            if (next == _selected) return;
            _selected = next;

            _blinkOn = true;
            _blinkTimer = 0f;
            Refresh(true);

            if (Audio != null) Audio.PlayUi(SoundId.MenuMove);
            AnnounceSelection();
        }

        public void Adjust(int delta)
        {
            MenuEntry entry = Selected;
            if (entry == null || entry.Adjust == null) return;

            entry.Adjust(delta);
            Refresh(true);

            if (Audio != null) Audio.PlayUi(SoundId.MenuMove);
            Announcer.Say(entry.Label + " " + (entry.Value != null ? entry.Value() : ""), AnnouncePriority.Normal);
        }

        public void Activate()
        {
            MenuEntry entry = Selected;
            if (entry == null) return;

            if (entry.Enabled != null && !entry.Enabled())
            {
                if (Audio != null) Audio.PlayUi(SoundId.MenuDenied);
                Announcer.Say(entry.Label + " is not available", AnnouncePriority.Assertive);
                return;
            }

            if (entry.Activate != null)
            {
                if (Audio != null) Audio.PlayUi(SoundId.MenuSelect);
                entry.Activate();
            }
            else if (entry.Adjust != null)
            {
                // A value row with no action: Enter nudges it forward, which is what players try.
                Adjust(1);
            }
        }

        private void AnnounceSelection()
        {
            MenuEntry entry = Selected;
            if (entry == null) return;

            string text = entry.Label;
            if (entry.Value != null) text += ", " + entry.Value();
            if (!string.IsNullOrEmpty(entry.Help)) text += ". " + entry.Help;

            Announcer.Say(text, AnnouncePriority.Polite);
            if (SelectionChanged != null) SelectionChanged(entry);
        }

        public void SetVisible(bool visible)
        {
            if (_root != null) _root.gameObject.SetActive(visible);
        }
    }
}
