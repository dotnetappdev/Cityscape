using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Accessibility
{
    /// <summary>
    /// Every accessibility option in one place, persisted to PlayerPrefs and broadcast when it
    /// changes so the UI, the renderer and the audio mixer can all react.
    ///
    /// These are not an afterthought bolted onto the options menu: the UI builder reads
    /// <see cref="UiScale"/> and <see cref="FontScale"/> when it lays out every panel, the
    /// radial picker reads <see cref="RadialTimeScale"/> and <see cref="StickyMenus"/>, and the
    /// overlays read <see cref="ColorMode"/>.
    /// </summary>
    public sealed class AccessibilitySettings
    {
        private static AccessibilitySettings _instance;
        public static AccessibilitySettings Instance
        {
            get
            {
                if (_instance == null)
                {
                    _instance = new AccessibilitySettings();
                    _instance.Load();
                }
                return _instance;
            }
        }

        /// <summary>Raised after any option changes.</summary>
        public event System.Action Changed;

        // ---- Vision ------------------------------------------------------------------

        private ColorVisionMode _colorMode = ColorVisionMode.Standard;
        public ColorVisionMode ColorMode
        {
            get { return _colorMode; }
            set { if (_colorMode != value) { _colorMode = value; Apply(); } }
        }

        /// <summary>Scales every panel, button and icon. 1.0 to 2.0.</summary>
        private float _uiScale = 1f;
        public float UiScale
        {
            get { return _uiScale; }
            set { float v = Mathf.Clamp(value, 0.8f, 2.0f); if (!Mathf.Approximately(_uiScale, v)) { _uiScale = v; Apply(); } }
        }

        /// <summary>Scales text on top of UiScale, for players who want big text in a normal layout.</summary>
        private float _fontScale = 1f;
        public float FontScale
        {
            get { return _fontScale; }
            set { float v = Mathf.Clamp(value, 0.8f, 2.2f); if (!Mathf.Approximately(_fontScale, v)) { _fontScale = v; Apply(); } }
        }

        /// <summary>Thicker outlines, solid panel fills, stronger focus ring.</summary>
        private bool _highContrastUi;
        public bool HighContrastUi
        {
            get { return _highContrastUi; }
            set { if (_highContrastUi != value) { _highContrastUi = value; Apply(); } }
        }

        /// <summary>Adds a visible focus ring and makes it follow keyboard and gamepad input.</summary>
        public bool AlwaysShowFocusRing = true;

        /// <summary>Draws zone overlays with stripe patterns as well as colour.</summary>
        private bool _overlayPatterns;
        public bool OverlayPatterns
        {
            get { return _overlayPatterns; }
            set { if (_overlayPatterns != value) { _overlayPatterns = value; Apply(); } }
        }

        // ---- Motion and timing -----------------------------------------------------------

        /// <summary>
        /// Stops screen shake, camera sway, weather parallax and UI bounce. Flashing lightning
        /// is reduced to a soft glow.
        /// </summary>
        private bool _reduceMotion;
        public bool ReduceMotion
        {
            get { return _reduceMotion; }
            set { if (_reduceMotion != value) { _reduceMotion = value; Apply(); } }
        }

        /// <summary>No full-screen flashes at all, for photosensitivity.</summary>
        public bool NoFlashing;

        /// <summary>
        /// Time scale while the radial picker is open. 0 freezes the game outright, which is the
        /// accessible default; 0.2 keeps the cinematic slow-motion feel.
        /// </summary>
        public float RadialTimeScale = 0.15f;

        /// <summary>
        /// Radial menu stays open on a click instead of needing the button held. Essential for
        /// one-handed play and for anyone who cannot hold a button and aim at once.
        /// </summary>
        public bool StickyMenus;

        /// <summary>Seconds a destructive action must be held to confirm. 0 disables hold-to-confirm.</summary>
        public float HoldToConfirmSeconds = 0f;

        /// <summary>Multiplies all camera pan and rotate speeds.</summary>
        public float CameraSpeedScale = 1f;

        /// <summary>Removes the dead zone wobble for players using assistive sticks.</summary>
        public float StickDeadzone = 0.18f;

        // ---- Audio and text ---------------------------------------------------------------

        /// <summary>Captions for notable sounds - sirens, thunder, construction, alarms.</summary>
        public bool SoundCaptions = true;

        /// <summary>Announces UI focus changes and important events as on-screen live text.</summary>
        public bool ScreenReaderAnnouncements = true;

        /// <summary>Speaks announcements aloud if a platform TTS hook has been registered.</summary>
        public bool SpeakAnnouncements;

        /// <summary>Seconds an announcement stays on screen.</summary>
        public float AnnouncementDuration = 4.5f;

        /// <summary>Mono output, for players with hearing in one ear.</summary>
        private bool _monoAudio;
        public bool MonoAudio
        {
            get { return _monoAudio; }
            set { if (_monoAudio != value) { _monoAudio = value; Apply(); } }
        }

        // ---- Gameplay assists -----------------------------------------------------------------

        /// <summary>Pauses automatically when a warning fires, so nothing is missed.</summary>
        public bool PauseOnAlert;

        /// <summary>Snaps the build cursor to the grid line nearest the pointer, easing fine aiming.</summary>
        public bool StrongCursorSnap = true;

        /// <summary>Larger pointer and a crosshair at the build cursor.</summary>
        public bool LargeCursor;

        private void Apply()
        {
            Save();
            Meshes.MaterialLibrary.RefreshForAccessibility(_colorMode);
            if (Changed != null) Changed();
        }

        /// <summary>Call after changing fields directly rather than through a property.</summary>
        public void NotifyChanged()
        {
            Apply();
        }

        // ---- Persistence ----------------------------------------------------------------------

        private const string Prefix = "cityscape.access.";

        public void Save()
        {
            PlayerPrefs.SetInt(Prefix + "colorMode", (int)_colorMode);
            PlayerPrefs.SetFloat(Prefix + "uiScale", _uiScale);
            PlayerPrefs.SetFloat(Prefix + "fontScale", _fontScale);
            PlayerPrefs.SetInt(Prefix + "highContrast", _highContrastUi ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "focusRing", AlwaysShowFocusRing ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "patterns", _overlayPatterns ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "reduceMotion", _reduceMotion ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "noFlash", NoFlashing ? 1 : 0);
            PlayerPrefs.SetFloat(Prefix + "radialTime", RadialTimeScale);
            PlayerPrefs.SetInt(Prefix + "sticky", StickyMenus ? 1 : 0);
            PlayerPrefs.SetFloat(Prefix + "holdConfirm", HoldToConfirmSeconds);
            PlayerPrefs.SetFloat(Prefix + "camSpeed", CameraSpeedScale);
            PlayerPrefs.SetFloat(Prefix + "deadzone", StickDeadzone);
            PlayerPrefs.SetInt(Prefix + "captions", SoundCaptions ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "announce", ScreenReaderAnnouncements ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "speak", SpeakAnnouncements ? 1 : 0);
            PlayerPrefs.SetFloat(Prefix + "announceDur", AnnouncementDuration);
            PlayerPrefs.SetInt(Prefix + "mono", _monoAudio ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "pauseAlert", PauseOnAlert ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "snap", StrongCursorSnap ? 1 : 0);
            PlayerPrefs.SetInt(Prefix + "bigCursor", LargeCursor ? 1 : 0);
            PlayerPrefs.Save();
        }

        public void Load()
        {
            _colorMode = (ColorVisionMode)PlayerPrefs.GetInt(Prefix + "colorMode", 0);
            _uiScale = PlayerPrefs.GetFloat(Prefix + "uiScale", 1f);
            _fontScale = PlayerPrefs.GetFloat(Prefix + "fontScale", 1f);
            _highContrastUi = PlayerPrefs.GetInt(Prefix + "highContrast", 0) == 1;
            AlwaysShowFocusRing = PlayerPrefs.GetInt(Prefix + "focusRing", 1) == 1;
            _overlayPatterns = PlayerPrefs.GetInt(Prefix + "patterns", 0) == 1;
            _reduceMotion = PlayerPrefs.GetInt(Prefix + "reduceMotion", 0) == 1;
            NoFlashing = PlayerPrefs.GetInt(Prefix + "noFlash", 0) == 1;
            RadialTimeScale = PlayerPrefs.GetFloat(Prefix + "radialTime", 0.15f);
            StickyMenus = PlayerPrefs.GetInt(Prefix + "sticky", 0) == 1;
            HoldToConfirmSeconds = PlayerPrefs.GetFloat(Prefix + "holdConfirm", 0f);
            CameraSpeedScale = PlayerPrefs.GetFloat(Prefix + "camSpeed", 1f);
            StickDeadzone = PlayerPrefs.GetFloat(Prefix + "deadzone", 0.18f);
            SoundCaptions = PlayerPrefs.GetInt(Prefix + "captions", 1) == 1;
            ScreenReaderAnnouncements = PlayerPrefs.GetInt(Prefix + "announce", 1) == 1;
            SpeakAnnouncements = PlayerPrefs.GetInt(Prefix + "speak", 0) == 1;
            AnnouncementDuration = PlayerPrefs.GetFloat(Prefix + "announceDur", 4.5f);
            _monoAudio = PlayerPrefs.GetInt(Prefix + "mono", 0) == 1;
            PauseOnAlert = PlayerPrefs.GetInt(Prefix + "pauseAlert", 0) == 1;
            StrongCursorSnap = PlayerPrefs.GetInt(Prefix + "snap", 1) == 1;
            LargeCursor = PlayerPrefs.GetInt(Prefix + "bigCursor", 0) == 1;
        }

        /// <summary>
        /// One-touch presets. Players rarely know which six toggles they need, so these set
        /// sensible groups in a single click.
        /// </summary>
        public void ApplyPreset(string preset)
        {
            switch (preset)
            {
                case "low_vision":
                    _uiScale = 1.6f;
                    _fontScale = 1.5f;
                    _highContrastUi = true;
                    AlwaysShowFocusRing = true;
                    LargeCursor = true;
                    _overlayPatterns = true;
                    break;

                case "colour_blind":
                    _colorMode = ColorVisionMode.Deuteranopia;
                    _overlayPatterns = true;
                    break;

                case "motor":
                    StickyMenus = true;
                    RadialTimeScale = 0f;
                    HoldToConfirmSeconds = 0f;
                    CameraSpeedScale = 0.7f;
                    StrongCursorSnap = true;
                    LargeCursor = true;
                    break;

                case "photosensitive":
                    NoFlashing = true;
                    _reduceMotion = true;
                    break;

                case "hearing":
                    SoundCaptions = true;
                    ScreenReaderAnnouncements = true;
                    _monoAudio = false;
                    break;

                case "reset":
                    _colorMode = ColorVisionMode.Standard;
                    _uiScale = 1f;
                    _fontScale = 1f;
                    _highContrastUi = false;
                    _overlayPatterns = false;
                    _reduceMotion = false;
                    NoFlashing = false;
                    RadialTimeScale = 0.15f;
                    StickyMenus = false;
                    HoldToConfirmSeconds = 0f;
                    CameraSpeedScale = 1f;
                    LargeCursor = false;
                    break;
            }
            Apply();
        }
    }
}
