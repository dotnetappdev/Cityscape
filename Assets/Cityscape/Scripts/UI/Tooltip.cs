using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;

namespace Cityscape.UI
{
    /// <summary>
    /// The hover card. Shows a title, a body and an optional cost line, positioned beside
    /// whatever raised it and nudged back on screen if it would overflow.
    /// </summary>
    public sealed class Tooltip : MonoBehaviour
    {
        private RectTransform _root;
        private Image _panel;
        private Text _title;
        private Text _body;
        private Text _cost;
        private CanvasGroup _group;
        private RectTransform _canvasRect;

        private float _showDelay = 0.25f;
        private float _timer;
        private bool _pending;
        private RectTransform _anchor;

        public void Build(Transform canvas)
        {
            _canvasRect = canvas as RectTransform;

            _panel = UiTheme.CreateBorderedPanel("Tooltip", canvas, UiTheme.PanelColor, UiTheme.EdgeColor);
            _root = _panel.rectTransform;
            _root.pivot = new Vector2(0f, 0f);
            _root.sizeDelta = new Vector2(300f * UiTheme.Scale, 100f * UiTheme.Scale);
            _panel.raycastTarget = false;

            _group = _panel.gameObject.AddComponent<CanvasGroup>();
            _group.alpha = 0f;
            _group.blocksRaycasts = false;

            float pad = UiTheme.Pad;

            _title = UiTheme.CreateText("Title", _root, "", UiTheme.FontBody, UiTheme.TextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(_title.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(pad, -pad), new Vector2(-pad * 2f, 20f * UiTheme.Scale));
            _title.fontStyle = FontStyle.Bold;

            _body = UiTheme.CreateText("Body", _root, "", UiTheme.FontSmall, UiTheme.DimTextColor, TextAnchor.UpperLeft);
            UiTheme.Anchor(_body.rectTransform, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, 1f),
                new Vector2(pad, -pad - 22f * UiTheme.Scale), new Vector2(-pad * 2f, 56f * UiTheme.Scale));

            _cost = UiTheme.CreateText("Cost", _root, "", UiTheme.FontSmall, UiTheme.AccentColor, TextAnchor.LowerLeft);
            UiTheme.Anchor(_cost.rectTransform, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, 0f),
                new Vector2(pad, pad), new Vector2(-pad * 2f, 18f * UiTheme.Scale));

            _panel.gameObject.SetActive(false);
        }

        public void Show(string title, string body, RectTransform anchor, string cost = null)
        {
            _title.text = title ?? string.Empty;
            _body.text = body ?? string.Empty;
            _cost.text = cost ?? string.Empty;
            _anchor = anchor;

            _pending = true;
            _timer = 0f;
            _panel.gameObject.SetActive(true);

            ResizeToContent();
        }

        public void Hide()
        {
            _pending = false;
            _group.alpha = 0f;
            _panel.gameObject.SetActive(false);
        }

        /// <summary>Grows the card to fit however much text it was given.</summary>
        private void ResizeToContent()
        {
            float width = 300f * UiTheme.Scale;
            float bodyHeight = _body.preferredHeight;
            float costHeight = string.IsNullOrEmpty(_cost.text) ? 0f : 20f * UiTheme.Scale;
            float height = 26f * UiTheme.Scale + bodyHeight + costHeight + UiTheme.Pad * 2f;

            _root.sizeDelta = new Vector2(width, height);
            _body.rectTransform.sizeDelta = new Vector2(-UiTheme.Pad * 2f, bodyHeight);
        }

        private void Update()
        {
            if (!_pending) return;

            _timer += Time.unscaledDeltaTime;
            float delay = AccessibilitySettings.Instance.ScreenReaderAnnouncements ? _showDelay * 0.5f : _showDelay;

            _group.alpha = Mathf.Clamp01((_timer - delay) * 6f);
            FollowAnchor();
        }

        /// <summary>
        /// Places the card beside its anchor, flipping to the other side and clamping to the
        /// screen so it never runs off the edge.
        /// </summary>
        private void FollowAnchor()
        {
            if (_anchor == null || _canvasRect == null) return;

            Vector3[] corners = new Vector3[4];
            _anchor.GetWorldCorners(corners);

            Vector2 local;
            RectTransformUtility.ScreenPointToLocalPointInRectangle(
                _canvasRect, RectTransformUtility.WorldToScreenPoint(null, corners[3]), null, out local);

            Vector2 size = _root.sizeDelta;
            Vector2 canvasSize = _canvasRect.rect.size;
            Vector2 position = local + new Vector2(UiTheme.Pad, 0f);

            // Flip left if there is no room to the right.
            if (position.x + size.x > canvasSize.x * 0.5f)
                position.x = local.x - size.x - UiTheme.Pad - _anchor.rect.width;

            // Clamp vertically.
            float bottom = -canvasSize.y * 0.5f;
            float top = canvasSize.y * 0.5f;
            position.y = Mathf.Clamp(position.y, bottom + UiTheme.Pad, top - size.y - UiTheme.Pad);

            _root.anchoredPosition = position;
        }
    }
}
