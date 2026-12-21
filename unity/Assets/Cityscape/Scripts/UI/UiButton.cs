using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;

namespace Cityscape.UI
{
    /// <summary>
    /// The one interactive control in the game.
    ///
    /// It is not Unity's <c>Button</c> because every control needs the same four things beyond a
    /// click: a tooltip, a screen-reader announcement, a visible focus ring for keyboard and
    /// gamepad players, and optional hold-to-confirm for anything destructive. Building that in
    /// once is cheaper than bolting it onto fifty buttons.
    /// </summary>
    public sealed class UiButton : MonoBehaviour,
        IPointerEnterHandler, IPointerExitHandler, IPointerDownHandler, IPointerUpHandler,
        ISelectHandler, IDeselectHandler, ISubmitHandler
    {
        private Image _background;
        private Text _label;
        private Image _focusRing;
        private Image _holdProgress;

        private System.Action _onClick;
        private string _tooltip;

        private bool _hovered;
        private bool _pressed;
        private bool _focused;
        private float _holdTimer;

        /// <summary>Set for destructive actions; uses the accessibility hold-to-confirm time.</summary>
        public bool RequiresHold;

        /// <summary>Shown as selected, for the active tool in the toolbar.</summary>
        public bool IsActive;

        /// <summary>Greyed out and unclickable.</summary>
        public bool IsEnabled = true;

        /// <summary>Extra text for the screen reader beyond the visible label.</summary>
        public string AccessibleDescription;

        public static AudioDirector Audio;
        public static Tooltip TooltipView;

        public Text Label { get { return _label; } }
        public Image Background { get { return _background; } }

        public void Initialise(Image background, Text label, string tooltip, System.Action onClick)
        {
            _background = background;
            _label = label;
            _tooltip = tooltip;
            _onClick = onClick;

            // Focus ring sits just outside the button so it never obscures the label.
            _focusRing = UiTheme.CreatePanel("FocusRing", transform, new Color(0f, 0f, 0f, 0f));
            _focusRing.raycastTarget = false;
            UiTheme.Stretch(_focusRing.rectTransform, -3f * UiTheme.Scale);
            _focusRing.transform.SetAsFirstSibling();

            // Hold-to-confirm fill, hidden until needed.
            _holdProgress = UiTheme.CreatePanel("HoldProgress", transform, new Color(1f, 1f, 1f, 0.22f));
            _holdProgress.raycastTarget = false;
            RectTransform hp = _holdProgress.rectTransform;
            hp.anchorMin = new Vector2(0f, 0f);
            hp.anchorMax = new Vector2(0f, 1f);
            hp.pivot = new Vector2(0f, 0.5f);
            hp.sizeDelta = Vector2.zero;

            RefreshVisual();
        }

        public void SetLabel(string text)
        {
            if (_label != null) _label.text = text;
        }

        public void SetTooltip(string text)
        {
            _tooltip = text;
        }

        private void Update()
        {
            if (!RequiresHold || !_pressed)
            {
                if (_holdTimer > 0f)
                {
                    _holdTimer = 0f;
                    UpdateHoldVisual(0f);
                }
                return;
            }

            float required = AccessibilitySettings.Instance.HoldToConfirmSeconds;
            if (required <= 0.01f) return;

            _holdTimer += Time.unscaledDeltaTime;
            UpdateHoldVisual(_holdTimer / required);

            if (_holdTimer >= required)
            {
                _pressed = false;
                _holdTimer = 0f;
                UpdateHoldVisual(0f);
                Fire();
            }
        }

        private void UpdateHoldVisual(float progress)
        {
            if (_holdProgress == null) return;
            RectTransform parent = transform as RectTransform;
            if (parent == null) return;

            float width = parent.rect.width * Mathf.Clamp01(progress);
            _holdProgress.rectTransform.sizeDelta = new Vector2(width, 0f);
        }

        private void Fire()
        {
            if (!IsEnabled)
            {
                if (Audio != null) Audio.PlayUi(SoundId.UiError);
                Announcer.Say((_label != null ? _label.text : "Button") + " is unavailable", AnnouncePriority.Normal);
                return;
            }

            if (Audio != null) Audio.PlayUi(SoundId.UiClick);
            if (_onClick != null) _onClick();
        }

        // ---- Pointer -------------------------------------------------------------

        public void OnPointerEnter(PointerEventData eventData)
        {
            _hovered = true;
            RefreshVisual();

            if (Audio != null && IsEnabled) Audio.PlayUi(SoundId.UiHover);
            ShowTooltip();
            AnnounceSelf();
        }

        public void OnPointerExit(PointerEventData eventData)
        {
            _hovered = false;
            _pressed = false;
            RefreshVisual();
            if (TooltipView != null) TooltipView.Hide();
        }

        public void OnPointerDown(PointerEventData eventData)
        {
            _pressed = true;
            RefreshVisual();
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            bool wasPressed = _pressed;
            _pressed = false;
            RefreshVisual();

            // With hold-to-confirm on, releasing early does nothing.
            if (!wasPressed) return;
            if (RequiresHold && AccessibilitySettings.Instance.HoldToConfirmSeconds > 0.01f) return;
            if (!_hovered) return;

            Fire();
        }

        // ---- Keyboard and gamepad -------------------------------------------------------

        public void OnSelect(BaseEventData eventData)
        {
            _focused = true;
            RefreshVisual();
            ShowTooltip();
            AnnounceSelf();
        }

        public void OnDeselect(BaseEventData eventData)
        {
            _focused = false;
            RefreshVisual();
        }

        public void OnSubmit(BaseEventData eventData)
        {
            Fire();
        }

        private void ShowTooltip()
        {
            if (TooltipView == null || string.IsNullOrEmpty(_tooltip)) return;
            TooltipView.Show(_label != null ? _label.text : string.Empty, _tooltip, transform as RectTransform);
        }

        private void AnnounceSelf()
        {
            string text = _label != null ? _label.text : "Button";
            if (!string.IsNullOrEmpty(AccessibleDescription)) text += ". " + AccessibleDescription;
            else if (!string.IsNullOrEmpty(_tooltip)) text += ". " + _tooltip;

            if (IsActive) text += ". Selected";
            if (!IsEnabled) text += ". Unavailable";

            Announcer.SayPolite(text);
        }

        /// <summary>Applies hover, press, active, disabled and focus states to the visuals.</summary>
        public void RefreshVisual()
        {
            if (_background == null) return;

            Color fill = UiTheme.PanelRaisedColor;

            if (!IsEnabled) fill = new Color(fill.r * 0.6f, fill.g * 0.6f, fill.b * 0.6f, fill.a * 0.7f);
            else if (_pressed) fill = UiTheme.AccentColor * 0.7f;
            else if (IsActive) fill = UiTheme.AccentColor * 0.45f;
            else if (_hovered) fill = Color.Lerp(fill, UiTheme.AccentColor, 0.28f);

            _background.color = fill;

            if (_label != null)
                _label.color = IsEnabled ? UiTheme.TextColor : UiTheme.DimTextColor;

            if (_focusRing != null)
            {
                bool show = _focused && (AccessibilitySettings.Instance.AlwaysShowFocusRing || _focused);
                _focusRing.color = show
                    ? UiTheme.FocusRingColor
                    : new Color(0f, 0f, 0f, 0f);
            }
        }
    }
}
