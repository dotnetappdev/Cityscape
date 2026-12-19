using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;

namespace Cityscape.UI
{
    /// <summary>
    /// Draws the announcer's live region and the sound captions.
    ///
    /// This is the visible half of the screen-reader support. It sits low on the screen, out of
    /// the way of the build tools, and uses a strong background so it stays readable over bright
    /// terrain.
    /// </summary>
    public sealed class AnnouncerView : MonoBehaviour
    {
        private Image _livePanel;
        private Text _liveText;
        private CanvasGroup _liveGroup;

        private RectTransform _captionRoot;
        private readonly Text[] _captionLines = new Text[3];
        private readonly Image[] _captionPanels = new Image[3];

        public void Build(Transform canvas)
        {
            // ---- Live region ----------------------------------------------------
            _livePanel = UiTheme.CreateBorderedPanel("LiveRegion", canvas, new Color(0f, 0f, 0f, 0.86f), UiTheme.AccentColor);
            UiTheme.Anchor(_livePanel.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                new Vector2(0f, 96f * UiTheme.Scale),
                new Vector2(760f * UiTheme.Scale, 40f * UiTheme.Scale));
            _livePanel.raycastTarget = false;

            _liveGroup = _livePanel.gameObject.AddComponent<CanvasGroup>();
            _liveGroup.alpha = 0f;
            _liveGroup.blocksRaycasts = false;

            _liveText = UiTheme.CreateText("Text", _livePanel.transform, "", UiTheme.FontBody, Color.white, TextAnchor.MiddleCenter);
            UiTheme.Stretch(_liveText.rectTransform, UiTheme.Pad);

            // ---- Captions --------------------------------------------------------
            _captionRoot = UiTheme.CreateRect("Captions", canvas);
            UiTheme.Anchor(_captionRoot, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                new Vector2(0f, 146f * UiTheme.Scale),
                new Vector2(520f * UiTheme.Scale, 100f * UiTheme.Scale));

            for (int i = 0; i < _captionLines.Length; i++)
            {
                Image panel = UiTheme.CreatePanel("Caption " + i, _captionRoot, new Color(0f, 0f, 0f, 0.74f));
                panel.raycastTarget = false;
                UiTheme.Anchor(panel.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                    new Vector2(0f, i * 28f * UiTheme.Scale),
                    new Vector2(480f * UiTheme.Scale, 24f * UiTheme.Scale));

                Text text = UiTheme.CreateText("Text", panel.transform, "", UiTheme.FontSmall, Color.white, TextAnchor.MiddleCenter);
                UiTheme.Stretch(text.rectTransform, 4f * UiTheme.Scale);

                _captionPanels[i] = panel;
                _captionLines[i] = text;
                panel.gameObject.SetActive(false);
            }

            if (Announcer.Instance != null)
                Announcer.Instance.AnnouncementChanged += OnAnnouncement;
        }

        private void OnDestroy()
        {
            if (Announcer.Instance != null)
                Announcer.Instance.AnnouncementChanged -= OnAnnouncement;
        }

        private void OnAnnouncement(string text, AnnouncePriority priority)
        {
            _liveText.text = text ?? string.Empty;

            // Assertive messages get the danger border so they stand out without relying on
            // the player hearing anything.
            Color border = priority == AnnouncePriority.Assertive ? UiTheme.DangerColor : UiTheme.AccentColor;
            foreach (Transform child in _livePanel.transform)
            {
                Image edge = child.GetComponent<Image>();
                if (edge != null && child.name != "Text") edge.color = border;
            }
        }

        private void Update()
        {
            UpdateLiveRegion();
            UpdateCaptions();
        }

        private void UpdateLiveRegion()
        {
            bool wanted = AccessibilitySettings.Instance.ScreenReaderAnnouncements
                          && Announcer.Instance != null
                          && !string.IsNullOrEmpty(Announcer.Instance.CurrentText);

            float target = wanted ? 1f : 0f;
            _liveGroup.alpha = Mathf.MoveTowards(_liveGroup.alpha, target, Time.unscaledDeltaTime * 6f);
        }

        private void UpdateCaptions()
        {
            var captions = SoundCaptions.Instance;
            if (captions == null || !AccessibilitySettings.Instance.SoundCaptions)
            {
                for (int i = 0; i < _captionPanels.Length; i++)
                    if (_captionPanels[i] != null) _captionPanels[i].gameObject.SetActive(false);
                return;
            }

            var active = captions.Active;
            for (int i = 0; i < _captionPanels.Length; i++)
            {
                if (i >= active.Count)
                {
                    _captionPanels[i].gameObject.SetActive(false);
                    continue;
                }

                var caption = active[active.Count - 1 - i];
                _captionPanels[i].gameObject.SetActive(true);

                string text = "[ " + caption.Text;
                if (!string.IsNullOrEmpty(caption.Direction)) text += ", " + caption.Direction;
                text += " ]";

                _captionLines[i].text = text;
                _captionLines[i].color = caption.Tint;
            }
        }
    }
}
