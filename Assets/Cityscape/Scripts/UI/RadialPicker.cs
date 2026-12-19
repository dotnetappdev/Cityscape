using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>One wedge of the wheel.</summary>
    public sealed class RadialOption
    {
        public string Id;
        public string Label;
        public string Detail;
        public Color Accent = Color.white;
        public bool Enabled = true;
        public string Cost;
        public string Shortcut;

        /// <summary>Set when this option opens a nested wheel instead of choosing something.</summary>
        public List<RadialOption> Children;

        public System.Action OnChosen;
    }

    /// <summary>
    /// The weapon-wheel-style picker.
    ///
    /// Hold the key, the game slows, the wheel blooms out of the cursor, you flick the mouse or
    /// stick towards what you want and release. The selected wedge grows, brightens and names
    /// itself in the middle; nested wheels let a category open into its contents without ever
    /// leaving the gesture.
    ///
    /// Accessibility is built into the mechanic rather than bolted on:
    ///  - <see cref="AccessibilitySettings.StickyMenus"/> turns hold-and-release into
    ///    click-to-open, pick, click-to-choose, for one-handed play.
    ///  - <see cref="AccessibilitySettings.RadialTimeScale"/> can freeze the game entirely
    ///    rather than merely slowing it.
    ///  - Every wedge is reachable with the arrow keys and announced as it is focused, so the
    ///    wheel is fully usable without aiming at all.
    /// </summary>
    public sealed class RadialPicker : MonoBehaviour
    {
        private const int Segments = 48;              // mesh resolution of each wedge arc
        private const float InnerRadiusFraction = 0.34f;

        private RectTransform _root;
        private Image _backdrop;
        private Image _hub;
        private Text _titleText;
        private Text _detailText;
        private Text _costText;
        private Text _hintText;
        private CanvasGroup _group;

        private readonly List<Wedge> _wedges = new List<Wedge>();
        private List<RadialOption> _options;
        private readonly Stack<List<RadialOption>> _breadcrumbs = new Stack<List<RadialOption>>();

        private int _highlighted = -1;
        private bool _isOpen;
        private float _openProgress;
        private float _radius = 150f;
        private Vector2 _centre;
        private float _savedTimeScale = 1f;
        private bool _keyboardMode;
        private float _lastTickTime;

        public AudioDirector Audio;

        /// <summary>Raised with the chosen option's id, or null when dismissed.</summary>
        public event System.Action<RadialOption> Chosen;

        public bool IsOpen { get { return _isOpen; } }

        private sealed class Wedge
        {
            public RadialOption Option;
            public Image Fill;
            public Text Label;
            public RectTransform Rect;
            public float CentreAngle;
            public float CurrentScale = 1f;
        }

        public void Build(Transform canvas)
        {
            _root = UiTheme.CreateRect("RadialPicker", canvas);
            UiTheme.Stretch(_root);

            _group = _root.gameObject.AddComponent<CanvasGroup>();
            _group.alpha = 0f;
            _group.blocksRaycasts = false;
            _group.interactable = false;

            // Dim everything behind the wheel so it reads as a modal gesture.
            _backdrop = UiTheme.CreatePanel("Backdrop", _root, new Color(0f, 0f, 0f, 0.45f));
            UiTheme.Stretch(_backdrop.rectTransform);
            _backdrop.raycastTarget = false;

            _hub = UiTheme.CreatePanel("Hub", _root, UiTheme.PanelColor);
            _hub.raycastTarget = false;
            _hub.sprite = UiTheme.CircleSprite;
            _hub.type = Image.Type.Simple;
            _hub.rectTransform.sizeDelta = Vector2.one * 150f;

            _titleText = UiTheme.CreateText("Title", _hub.transform, "", UiTheme.FontLarge, UiTheme.TextColor, TextAnchor.LowerCenter);
            UiTheme.Anchor(_titleText.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, 14f * UiTheme.Scale), new Vector2(250f * UiTheme.Scale, 30f * UiTheme.Scale));

            _detailText = UiTheme.CreateText("Detail", _hub.transform, "", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.UpperCenter);
            UiTheme.Anchor(_detailText.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, -10f * UiTheme.Scale), new Vector2(230f * UiTheme.Scale, 48f * UiTheme.Scale));

            _costText = UiTheme.CreateText("Cost", _hub.transform, "", UiTheme.FontBody, UiTheme.AccentColor, TextAnchor.UpperCenter);
            UiTheme.Anchor(_costText.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, -62f * UiTheme.Scale), new Vector2(200f * UiTheme.Scale, 24f * UiTheme.Scale));

            _hintText = UiTheme.CreateText("Hint", _root, "", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.LowerCenter);
            UiTheme.Anchor(_hintText.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                new Vector2(0.5f, 0f), new Vector2(0f, 24f * UiTheme.Scale), new Vector2(620f * UiTheme.Scale, 22f * UiTheme.Scale));

            _root.gameObject.SetActive(false);
        }

        // ---- Opening and closing ------------------------------------------------------

        /// <summary>Opens the wheel at a screen position with a set of options.</summary>
        public void Open(List<RadialOption> options, Vector2 screenCentre, string title = null)
        {
            if (options == null || options.Count == 0) return;

            _options = options;
            _breadcrumbs.Clear();
            _centre = screenCentre;
            _isOpen = true;
            _openProgress = 0f;
            _highlighted = -1;
            _keyboardMode = false;

            _radius = Mathf.Min(Screen.height * 0.3f, 260f) * UiTheme.Scale;

            _root.gameObject.SetActive(true);
            _group.blocksRaycasts = true;

            RebuildWedges();
            ApplyTimeScale(true);

            if (Audio != null) Audio.PlayUi(SoundId.RadialOpen);

            string announce = string.IsNullOrEmpty(title) ? "Build wheel open" : title + " wheel open";
            announce += ". " + options.Count + " options. ";
            announce += AccessibilitySettings.Instance.StickyMenus
                ? "Use the arrow keys or point, then click to choose."
                : "Point and release to choose, or use the arrow keys.";
            Announcer.Say(announce, AnnouncePriority.Assertive);

            _hintText.text = AccessibilitySettings.Instance.StickyMenus
                ? "Arrow keys or mouse to aim    Enter or click to choose    Esc to cancel"
                : "Aim and release to choose    Arrow keys also work    Esc to cancel";
        }

        /// <summary>Closes without choosing.</summary>
        public void Cancel()
        {
            if (!_isOpen) return;
            Close();
            if (Audio != null) Audio.PlayUi(SoundId.UiCancel);
            Announcer.Say("Wheel closed", AnnouncePriority.Polite);
            if (Chosen != null) Chosen(null);
        }

        /// <summary>Confirms whatever is currently highlighted.</summary>
        public void Confirm()
        {
            if (!_isOpen) return;

            if (_highlighted < 0 || _highlighted >= _wedges.Count)
            {
                Cancel();
                return;
            }

            RadialOption option = _wedges[_highlighted].Option;

            if (!option.Enabled)
            {
                if (Audio != null) Audio.PlayUi(SoundId.UiError);
                Announcer.Say(option.Label + " is not available yet", AnnouncePriority.Assertive);
                return;
            }

            // A category: descend into its children rather than closing.
            if (option.Children != null && option.Children.Count > 0)
            {
                _breadcrumbs.Push(_options);
                _options = option.Children;
                _highlighted = -1;
                _openProgress = 0.35f;
                RebuildWedges();

                if (Audio != null) Audio.PlayUi(SoundId.RadialOpen);
                Announcer.Say(option.Label + ". " + option.Children.Count + " options.", AnnouncePriority.Assertive);
                return;
            }

            Close();
            if (Audio != null) Audio.PlayUi(SoundId.UiConfirm);
            Announcer.Say(option.Label + " selected", AnnouncePriority.Normal);

            if (option.OnChosen != null) option.OnChosen();
            if (Chosen != null) Chosen(option);
        }

        /// <summary>Steps back up one level of a nested wheel.</summary>
        public bool GoBack()
        {
            if (!_isOpen || _breadcrumbs.Count == 0) return false;

            _options = _breadcrumbs.Pop();
            _highlighted = -1;
            _openProgress = 0.35f;
            RebuildWedges();

            if (Audio != null) Audio.PlayUi(SoundId.RadialClose);
            Announcer.Say("Back", AnnouncePriority.Polite);
            return true;
        }

        private void Close()
        {
            _isOpen = false;
            _group.blocksRaycasts = false;
            _root.gameObject.SetActive(false);
            ApplyTimeScale(false);
        }

        /// <summary>
        /// Slows or freezes the game while the wheel is open. Saved and restored rather than
        /// assumed to be 1, so it composes with the clock's own pause.
        /// </summary>
        private void ApplyTimeScale(bool opening)
        {
            if (opening)
            {
                _savedTimeScale = Time.timeScale;
                Time.timeScale = Mathf.Clamp01(AccessibilitySettings.Instance.RadialTimeScale);
            }
            else
            {
                Time.timeScale = _savedTimeScale;
            }
        }

        // ---- Wedge construction -----------------------------------------------------------

        private void RebuildWedges()
        {
            for (int i = 0; i < _wedges.Count; i++)
                if (_wedges[i].Rect != null) Destroy(_wedges[i].Rect.gameObject);
            _wedges.Clear();

            int count = _options.Count;
            float sweep = 360f / count;

            for (int i = 0; i < count; i++)
            {
                RadialOption option = _options[i];

                // Start at the top and go clockwise, which is what players expect.
                float centreAngle = 90f - sweep * i - sweep * 0.5f;

                RectTransform rect = UiTheme.CreateRect("Wedge " + i, _root);
                rect.sizeDelta = Vector2.one * (_radius * 2f);

                var image = rect.gameObject.AddComponent<Image>();
                image.raycastTarget = false;

                // Unity's Image can draw a radial slice natively; using it avoids generating a
                // mesh per wedge and still gives clean edges at any scale.
                image.type = Image.Type.Filled;
                image.fillMethod = Image.FillMethod.Radial360;
                image.fillOrigin = (int)Image.Origin360.Top;
                image.fillClockwise = true;
                image.fillAmount = (sweep - 2.2f) / 360f;
                image.sprite = UiTheme.CircleSprite;

                // Rotate so the slice sits where this wedge belongs.
                rect.localRotation = Quaternion.Euler(0f, 0f, -(sweep * i) - 1.1f);

                Color accent = ColorVision.Adapt(option.Accent, AccessibilitySettings.Instance.ColorMode);
                image.color = WedgeColor(accent, option.Enabled, false);

                // Label, placed out along the wedge's bisector and kept upright.
                RectTransform labelHolder = UiTheme.CreateRect("Label " + i, _root);
                float labelRadius = _radius * 0.68f;
                float radians = centreAngle * Mathf.Deg2Rad;
                labelHolder.anchoredPosition = new Vector2(Mathf.Cos(radians), Mathf.Sin(radians)) * labelRadius;
                labelHolder.sizeDelta = new Vector2(_radius * 0.78f, 46f * UiTheme.Scale);

                Text label = UiTheme.CreateText("Text", labelHolder, option.Label, UiTheme.FontBody,
                    option.Enabled ? UiTheme.TextColor : UiTheme.DimTextColor, TextAnchor.MiddleCenter);
                UiTheme.Stretch(label.rectTransform);

                if (!string.IsNullOrEmpty(option.Shortcut))
                {
                    Text shortcut = UiTheme.CreateText("Shortcut", labelHolder, option.Shortcut, UiTheme.FontSmall,
                        UiTheme.AccentColor, TextAnchor.UpperCenter);
                    UiTheme.Anchor(shortcut.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                        new Vector2(0.5f, 1f), new Vector2(0f, -2f), new Vector2(80f * UiTheme.Scale, 18f * UiTheme.Scale));
                }

                _wedges.Add(new Wedge
                {
                    Option = option,
                    Fill = image,
                    Label = label,
                    Rect = rect,
                    CentreAngle = centreAngle
                });
            }

            PositionAll();
        }

        private Color WedgeColor(Color accent, bool enabled, bool highlighted)
        {
            if (!enabled) return new Color(0.25f, 0.25f, 0.28f, 0.55f);
            if (highlighted) return new Color(accent.r, accent.g, accent.b, 0.92f);
            return new Color(accent.r * 0.55f, accent.g * 0.55f, accent.b * 0.55f, 0.72f);
        }

        private void PositionAll()
        {
            _hub.rectTransform.anchoredPosition = ScreenToUi(_centre);
            _hub.rectTransform.sizeDelta = Vector2.one * (_radius * InnerRadiusFraction * 2f);

            for (int i = 0; i < _wedges.Count; i++)
            {
                Wedge w = _wedges[i];
                w.Rect.anchoredPosition = ScreenToUi(_centre);

                float radians = w.CentreAngle * Mathf.Deg2Rad;
                RectTransform labelHolder = w.Label.rectTransform.parent as RectTransform;
                if (labelHolder != null)
                    labelHolder.anchoredPosition = ScreenToUi(_centre) +
                        new Vector2(Mathf.Cos(radians), Mathf.Sin(radians)) * (_radius * 0.68f);
            }
        }

        /// <summary>Screen pixels to canvas-local coordinates for an overlay canvas.</summary>
        private Vector2 ScreenToUi(Vector2 screen)
        {
            Canvas canvas = _root.GetComponentInParent<Canvas>();
            if (canvas == null) return screen;

            RectTransform canvasRect = canvas.transform as RectTransform;
            if (canvasRect == null) return screen;

            Vector2 local;
            RectTransformUtility.ScreenPointToLocalPointInRectangle(
                canvasRect, screen,
                canvas.renderMode == RenderMode.ScreenSpaceOverlay ? null : canvas.worldCamera,
                out local);
            return local;
        }

        // ---- Per-frame -------------------------------------------------------------------

        private void Update()
        {
            if (!_isOpen) return;

            // Bloom open.
            _openProgress = Mathf.Min(1f, _openProgress + Time.unscaledDeltaTime * 6.5f);
            float eased = AccessibilitySettings.Instance.ReduceMotion
                ? 1f
                : Easing.OutBack(_openProgress, 1.3f);

            _group.alpha = Mathf.Clamp01(_openProgress * 2f);
            _root.localScale = Vector3.one;

            for (int i = 0; i < _wedges.Count; i++)
            {
                Wedge w = _wedges[i];
                bool highlighted = i == _highlighted;

                float targetScale = highlighted ? 1.09f : 1f;
                w.CurrentScale = AccessibilitySettings.Instance.ReduceMotion
                    ? targetScale
                    : Easing.Approach(w.CurrentScale, targetScale, 14f, Time.unscaledDeltaTime);

                w.Rect.localScale = Vector3.one * (w.CurrentScale * eased);

                Color accent = ColorVision.Adapt(w.Option.Accent, AccessibilitySettings.Instance.ColorMode);
                w.Fill.color = WedgeColor(accent, w.Option.Enabled, highlighted);

                if (w.Label != null)
                {
                    w.Label.fontStyle = highlighted ? FontStyle.Bold : FontStyle.Normal;
                    w.Label.color = w.Option.Enabled
                        ? (highlighted ? Color.white : UiTheme.TextColor)
                        : UiTheme.DimTextColor;
                }
            }

            UpdateHub();
        }

        private void UpdateHub()
        {
            if (_highlighted >= 0 && _highlighted < _wedges.Count)
            {
                RadialOption option = _wedges[_highlighted].Option;
                _titleText.text = option.Label;
                _detailText.text = option.Detail ?? string.Empty;
                _costText.text = option.Cost ?? string.Empty;
                _costText.color = option.Enabled ? UiTheme.AccentColor : UiTheme.DangerColor;
            }
            else
            {
                _titleText.text = _breadcrumbs.Count > 0 ? "Choose" : "Build";
                _detailText.text = "Aim at an option";
                _costText.text = string.Empty;
            }
        }

        /// <summary>
        /// Called by the input router with the aim vector from the mouse or the right stick.
        /// A dead zone in the middle means a small wobble does not change the selection.
        /// </summary>
        public void UpdateAim(Vector2 pointerScreenPosition, Vector2 stickDirection)
        {
            if (!_isOpen) return;

            Vector2 direction;

            if (stickDirection.sqrMagnitude > AccessibilitySettings.Instance.StickDeadzone * AccessibilitySettings.Instance.StickDeadzone)
            {
                direction = stickDirection;
                _keyboardMode = false;
            }
            else
            {
                Vector2 delta = pointerScreenPosition - _centre;
                float deadzone = _radius * InnerRadiusFraction * 0.8f;

                if (delta.sqrMagnitude < deadzone * deadzone)
                {
                    // Inside the hub: keep whatever the keyboard chose, otherwise clear.
                    if (!_keyboardMode) SetHighlighted(-1);
                    return;
                }
                direction = delta;
                _keyboardMode = false;
            }

            float angle = Mathf.Atan2(direction.y, direction.x) * Mathf.Rad2Deg;
            SetHighlighted(IndexForAngle(angle));
        }

        private int IndexForAngle(float angleDegrees)
        {
            int count = _wedges.Count;
            if (count == 0) return -1;

            float sweep = 360f / count;
            // Wedge 0 is centred at 90 - sweep/2, going clockwise.
            float offset = Mathf.Repeat(90f - angleDegrees, 360f);
            return Mathf.Clamp(Mathf.FloorToInt(offset / sweep), 0, count - 1);
        }

        private void SetHighlighted(int index)
        {
            if (index == _highlighted) return;
            _highlighted = index;

            if (index >= 0 && index < _wedges.Count)
            {
                // The tick is rate-limited so sweeping across the wheel does not machine-gun.
                if (Time.unscaledTime - _lastTickTime > 0.04f)
                {
                    _lastTickTime = Time.unscaledTime;
                    if (Audio != null) Audio.PlayUi(SoundId.RadialTick);
                }

                RadialOption option = _wedges[index].Option;
                string announcement = option.Label;
                if (!string.IsNullOrEmpty(option.Cost)) announcement += ", " + option.Cost;
                if (!option.Enabled) announcement += ", locked";
                if (option.Children != null && option.Children.Count > 0)
                    announcement += ", " + option.Children.Count + " more inside";
                Announcer.SayPolite(announcement);
            }
        }

        /// <summary>Arrow-key and d-pad navigation, which makes the wheel usable without aiming.</summary>
        public void StepSelection(int delta)
        {
            if (!_isOpen || _wedges.Count == 0) return;

            _keyboardMode = true;
            int next = _highlighted < 0
                ? (delta > 0 ? 0 : _wedges.Count - 1)
                : (int)Mathf.Repeat(_highlighted + delta, _wedges.Count);

            SetHighlighted(next);
        }

        /// <summary>Jumps straight to an option by its shortcut key.</summary>
        public bool SelectByShortcut(string shortcut)
        {
            if (!_isOpen || string.IsNullOrEmpty(shortcut)) return false;

            for (int i = 0; i < _wedges.Count; i++)
            {
                if (_wedges[i].Option.Shortcut == shortcut)
                {
                    SetHighlighted(i);
                    Confirm();
                    return true;
                }
            }
            return false;
        }
    }
}
