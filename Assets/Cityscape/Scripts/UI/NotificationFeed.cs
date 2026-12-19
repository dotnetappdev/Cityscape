using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Simulation;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>
    /// The running list of things that have happened: fires, milestones, shortages, harvests.
    ///
    /// Entries are clickable and jump the camera to where the event happened, which is the whole
    /// point - a warning the player cannot find is not much of a warning. Critical items also go
    /// straight to the announcer so they are not missed.
    /// </summary>
    public sealed class NotificationFeed : MonoBehaviour
    {
        private sealed class Entry
        {
            public CityAlert Alert;
            public RectTransform Rect;
            public Image Background;
            public Text Title;
            public Text Detail;
            public float Expiry;
            public float Alpha = 1f;
        }

        private RectTransform _root;
        private readonly List<Entry> _entries = new List<Entry>();

        public int MaxVisible = 6;
        public float EntryLifetime = 22f;

        /// <summary>Set by the bootstrap so clicking an entry moves the camera.</summary>
        public System.Action<Coord> FocusRequested;

        public void Build(Transform canvas)
        {
            _root = UiTheme.CreateRect("NotificationFeed", canvas);
            UiTheme.Anchor(_root, new Vector2(1f, 1f), new Vector2(1f, 1f), new Vector2(1f, 1f),
                new Vector2(-UiTheme.Pad, -72f * UiTheme.Scale),
                new Vector2(320f * UiTheme.Scale, 400f * UiTheme.Scale));
        }

        public void Push(CityAlert alert)
        {
            // Collapse a repeat of the same title rather than stacking five identical warnings.
            for (int i = 0; i < _entries.Count; i++)
            {
                if (_entries[i].Alert.Title == alert.Title)
                {
                    _entries[i].Alert = alert;
                    _entries[i].Expiry = Time.unscaledTime + EntryLifetime;
                    _entries[i].Detail.text = alert.Detail;
                    return;
                }
            }

            var entry = new Entry
            {
                Alert = alert,
                Expiry = Time.unscaledTime + EntryLifetime
            };

            Color tint = TintFor(alert.Level);

            entry.Background = UiTheme.CreateBorderedPanel("Alert", _root, UiTheme.PanelColor, tint);
            entry.Rect = entry.Background.rectTransform;
            entry.Rect.pivot = new Vector2(1f, 1f);
            entry.Rect.anchorMin = new Vector2(1f, 1f);
            entry.Rect.anchorMax = new Vector2(1f, 1f);
            entry.Rect.sizeDelta = new Vector2(320f * UiTheme.Scale, 52f * UiTheme.Scale);

            // A colour stripe plus a symbol, so severity is never carried by colour alone.
            Image stripe = UiTheme.CreatePanel("Stripe", entry.Rect, tint);
            stripe.raycastTarget = false;
            UiTheme.Anchor(stripe.rectTransform, new Vector2(0f, 0f), new Vector2(0f, 1f), new Vector2(0f, 0.5f),
                Vector2.zero, new Vector2(4f * UiTheme.Scale, 0f));

            Text symbol = UiTheme.CreateText("Symbol", entry.Rect, SymbolFor(alert.Level), UiTheme.FontBody, tint, TextAnchor.MiddleCenter);
            UiTheme.Anchor(symbol.rectTransform, new Vector2(0f, 0.5f), new Vector2(0f, 0.5f), new Vector2(0f, 0.5f),
                new Vector2(8f * UiTheme.Scale, 0f), new Vector2(22f * UiTheme.Scale, 22f * UiTheme.Scale));

            float textLeft = 34f * UiTheme.Scale;

            entry.Title = UiTheme.CreateText("Title", entry.Rect, alert.Title, UiTheme.FontBody, UiTheme.TextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(entry.Title.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(textLeft, -6f * UiTheme.Scale), new Vector2(-(textLeft + UiTheme.Pad), 18f * UiTheme.Scale));
            entry.Title.fontStyle = FontStyle.Bold;

            entry.Detail = UiTheme.CreateText("Detail", entry.Rect, alert.Detail, UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(entry.Detail.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(textLeft, -24f * UiTheme.Scale), new Vector2(-(textLeft + UiTheme.Pad), 24f * UiTheme.Scale));

            if (alert.HasLocation)
            {
                var button = entry.Background.gameObject.AddComponent<UiButton>();
                Coord location = alert.Location;
                button.Initialise(entry.Background, entry.Title, "Click to view", () =>
                {
                    if (FocusRequested != null) FocusRequested(location);
                });
                button.AccessibleDescription = alert.Detail + ". Activate to move the camera there.";
            }

            _entries.Insert(0, entry);

            // Announce anything the player must not miss.
            if (alert.Level >= AlertLevel.Warning)
                Announcer.Say(alert.Title + ". " + alert.Detail,
                    alert.Level == AlertLevel.Critical ? AnnouncePriority.Assertive : AnnouncePriority.Normal);

            while (_entries.Count > MaxVisible) Remove(_entries.Count - 1);
            Relayout();
        }

        private Color TintFor(AlertLevel level)
        {
            switch (level)
            {
                case AlertLevel.Good: return UiTheme.PositiveColor;
                case AlertLevel.Warning: return UiTheme.WarningColor;
                case AlertLevel.Critical: return UiTheme.DangerColor;
                default: return UiTheme.AccentColor;
            }
        }

        /// <summary>A text glyph per severity, so the feed is readable without colour.</summary>
        private static string SymbolFor(AlertLevel level)
        {
            switch (level)
            {
                case AlertLevel.Good: return "+";
                case AlertLevel.Warning: return "!";
                case AlertLevel.Critical: return "!!";
                default: return "i";
            }
        }

        private void Remove(int index)
        {
            if (index < 0 || index >= _entries.Count) return;
            if (_entries[index].Rect != null) Destroy(_entries[index].Rect.gameObject);
            _entries.RemoveAt(index);
        }

        private void Relayout()
        {
            float y = 0f;
            for (int i = 0; i < _entries.Count; i++)
            {
                Entry e = _entries[i];
                e.Rect.anchoredPosition = new Vector2(0f, -y);
                y += e.Rect.sizeDelta.y + 6f * UiTheme.Scale;
            }
        }

        private void Update()
        {
            float now = Time.unscaledTime;
            bool changed = false;

            for (int i = _entries.Count - 1; i >= 0; i--)
            {
                Entry e = _entries[i];
                float remaining = e.Expiry - now;

                if (remaining <= 0f)
                {
                    Remove(i);
                    changed = true;
                    continue;
                }

                // Fade out over the last second.
                float targetAlpha = Mathf.Clamp01(remaining);
                if (!Mathf.Approximately(targetAlpha, e.Alpha))
                {
                    e.Alpha = targetAlpha;
                    Color c = e.Background.color;
                    c.a = UiTheme.PanelColor.a * targetAlpha;
                    e.Background.color = c;
                }
            }

            if (changed) Relayout();
        }

        public void ClearAll()
        {
            for (int i = _entries.Count - 1; i >= 0; i--) Remove(i);
        }
    }
}
