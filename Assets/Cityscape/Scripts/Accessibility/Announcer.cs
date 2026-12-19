using System.Collections.Generic;
using UnityEngine;

namespace Cityscape.Accessibility
{
    /// <summary>Importance of an announcement, which decides whether it interrupts.</summary>
    public enum AnnouncePriority
    {
        /// <summary>Focus changes and hover text. Replaced immediately by anything newer.</summary>
        Polite = 0,
        /// <summary>Results of the player's own actions.</summary>
        Normal = 1,
        /// <summary>Warnings and failures. Jumps the queue.</summary>
        Assertive = 2
    }

    /// <summary>
    /// The game's live region. Everything a sighted player learns from a flash of colour or a
    /// sound gets routed through here as text: what the cursor is over, whether a placement
    /// succeeded and why not, which overlay is showing, what just went wrong in the city.
    ///
    /// It is a plain queue with no UI of its own - <c>AnnouncerView</c> in the UI layer renders
    /// it, and an optional speech hook can read it aloud.
    /// </summary>
    public sealed class Announcer : MonoBehaviour
    {
        public struct Announcement
        {
            public string Text;
            public AnnouncePriority Priority;
            public float Expiry;
        }

        private static Announcer _instance;
        public static Announcer Instance { get { return _instance; } }

        private readonly Queue<Announcement> _pending = new Queue<Announcement>();
        private Announcement _current;
        private bool _hasCurrent;

        /// <summary>
        /// Hook for platform text-to-speech. Unity has no built-in TTS, so a project that wants
        /// speech assigns this from a native plugin or an OS bridge.
        /// </summary>
        public static System.Action<string> SpeechHook;

        /// <summary>The text currently showing, or empty.</summary>
        public string CurrentText { get { return _hasCurrent ? _current.Text : string.Empty; } }
        public AnnouncePriority CurrentPriority { get { return _hasCurrent ? _current.Priority : AnnouncePriority.Polite; } }

        /// <summary>Raised when the visible announcement changes, so the view can refresh.</summary>
        public event System.Action<string, AnnouncePriority> AnnouncementChanged;

        private string _lastPoliteText = string.Empty;

        private void Awake()
        {
            _instance = this;
        }

        private void OnDestroy()
        {
            if (_instance == this) _instance = null;
        }

        /// <summary>Queues text. Safe to call before the announcer exists - it is simply dropped.</summary>
        public static void Say(string text, AnnouncePriority priority = AnnouncePriority.Normal)
        {
            if (_instance != null) _instance.Enqueue(text, priority);
        }

        /// <summary>
        /// For hover and focus text. Repeated identical polite messages are dropped, which
        /// stops the mouse moving across a toolbar from flooding the region.
        /// </summary>
        public static void SayPolite(string text)
        {
            if (_instance == null) return;
            if (text == _instance._lastPoliteText) return;
            _instance._lastPoliteText = text;
            _instance.Enqueue(text, AnnouncePriority.Polite);
        }

        public void Enqueue(string text, AnnouncePriority priority)
        {
            var settings = AccessibilitySettings.Instance;
            if (!settings.ScreenReaderAnnouncements) return;
            if (string.IsNullOrEmpty(text)) return;

            var item = new Announcement
            {
                Text = text,
                Priority = priority,
                Expiry = Time.unscaledTime + settings.AnnouncementDuration
            };

            if (priority == AnnouncePriority.Assertive)
            {
                // Warnings interrupt whatever is showing and clear politeness behind them.
                _pending.Clear();
                Show(item);
                return;
            }

            if (priority == AnnouncePriority.Polite && _hasCurrent && _current.Priority > AnnouncePriority.Polite)
                return;   // do not talk over a result with hover chatter

            if (!_hasCurrent) Show(item);
            else _pending.Enqueue(item);
        }

        private void Show(Announcement item)
        {
            _current = item;
            _hasCurrent = true;

            if (AccessibilitySettings.Instance.SpeakAnnouncements && SpeechHook != null)
                SpeechHook(item.Text);

            if (AnnouncementChanged != null) AnnouncementChanged(item.Text, item.Priority);
        }

        private void Update()
        {
            if (!_hasCurrent) 
            {
                if (_pending.Count > 0) Show(_pending.Dequeue());
                return;
            }

            if (Time.unscaledTime < _current.Expiry) return;

            if (_pending.Count > 0)
            {
                Show(_pending.Dequeue());
            }
            else
            {
                _hasCurrent = false;
                if (AnnouncementChanged != null) AnnouncementChanged(string.Empty, AnnouncePriority.Polite);
            }
        }

        /// <summary>
        /// Builds the sentence describing whatever the build cursor is over. Kept here so the
        /// wording is consistent wherever it is announced from.
        /// </summary>
        public static string DescribeTile(Util.Coord coord, string terrain, string zone, string building, string road, int fertility)
        {
            var sb = new System.Text.StringBuilder(96);
            sb.Append("Tile ").Append(coord.X).Append(", ").Append(coord.Z).Append(". ");

            if (!string.IsNullOrEmpty(building)) sb.Append(building).Append(". ");
            else if (!string.IsNullOrEmpty(road)) sb.Append(road).Append(". ");

            sb.Append(terrain);
            if (!string.IsNullOrEmpty(zone)) sb.Append(", zoned ").Append(zone);
            if (fertility > 0) sb.Append(", soil ").Append(FertilityWord(fertility));
            sb.Append('.');
            return sb.ToString();
        }

        private static string FertilityWord(int fertility)
        {
            if (fertility > 200) return "excellent";
            if (fertility > 150) return "good";
            if (fertility > 100) return "fair";
            if (fertility > 50) return "poor";
            return "barren";
        }
    }
}
