using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.UI
{
    /// <summary>
    /// The corner minimap.
    ///
    /// It rasterises the whole grid into a texture - terrain, water, roads, buildings and
    /// whichever data overlay is active - and draws the camera's view as an outline on top.
    /// Clicking jumps the camera. The texture is rebuilt a few times a second rather than every
    /// frame, which is plenty for something this size.
    /// </summary>
    public sealed class MiniMap : MonoBehaviour, IPointerClickHandler, IDragHandler
    {
        private WorldGrid _grid;
        private RoadNetwork _roads;
        private BuildingRegistry _buildings;
        private Camera _camera;

        private RawImage _image;
        private Texture2D _texture;
        private Color32[] _pixels;
        private RectTransform _rect;
        private RectTransform _viewBox;

        private float _refreshTimer;
        private int _size;

        /// <summary>Supplies the overlay colour for a tile, or transparent for none.</summary>
        public System.Func<Coord, Color> OverlayProvider;

        /// <summary>Raised when the player clicks somewhere on the map.</summary>
        public System.Action<Coord> FocusRequested;

        public void Build(Transform canvas, WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings, Camera camera)
        {
            _grid = grid;
            _roads = roads;
            _buildings = buildings;
            _camera = camera;
            _size = Mathf.Max(grid.Width, grid.Depth);

            Image frame = UiTheme.CreateBorderedPanel("MiniMap", canvas, UiTheme.PanelColor, UiTheme.EdgeColor);
            float side = 190f * UiTheme.Scale;
            UiTheme.Anchor(frame.rectTransform, new Vector2(0f, 0f), new Vector2(0f, 0f), new Vector2(0f, 0f),
                new Vector2(UiTheme.Pad, 120f * UiTheme.Scale), new Vector2(side, side));

            RectTransform holder = UiTheme.CreateRect("Image", frame.transform);
            UiTheme.Stretch(holder, 3f * UiTheme.Scale);
            _rect = holder;

            _image = holder.gameObject.AddComponent<RawImage>();
            _image.raycastTarget = true;

            _texture = new Texture2D(_size, _size, TextureFormat.RGBA32, false)
            {
                name = "Minimap",
                filterMode = FilterMode.Point,
                wrapMode = TextureWrapMode.Clamp,
                hideFlags = HideFlags.DontSave
            };
            _pixels = new Color32[_size * _size];
            _image.texture = _texture;

            // Camera view outline, drawn as four thin images so it stays crisp.
            _viewBox = UiTheme.CreateRect("ViewBox", holder);
            _viewBox.pivot = new Vector2(0.5f, 0.5f);
            _viewBox.anchorMin = new Vector2(0f, 0f);
            _viewBox.anchorMax = new Vector2(0f, 0f);
            AddOutlineEdge(_viewBox, "Top", new Vector2(0f, 1f), new Vector2(1f, 1f), true);
            AddOutlineEdge(_viewBox, "Bottom", new Vector2(0f, 0f), new Vector2(1f, 0f), true);
            AddOutlineEdge(_viewBox, "Left", new Vector2(0f, 0f), new Vector2(0f, 1f), false);
            AddOutlineEdge(_viewBox, "Right", new Vector2(1f, 0f), new Vector2(1f, 1f), false);

            // A label so the minimap is identifiable to a screen reader.
            var button = holder.gameObject.AddComponent<UiButton>();
            Text hidden = UiTheme.CreateText("Name", holder, "", 1, new Color(0, 0, 0, 0), TextAnchor.MiddleCenter);
            button.Initialise(null, hidden, "Click to move the camera", null);
            button.AccessibleDescription = "Minimap. Click anywhere to move the camera there.";

            Redraw();
        }

        private void AddOutlineEdge(RectTransform parent, string name, Vector2 anchorMin, Vector2 anchorMax, bool horizontal)
        {
            RectTransform rect = UiTheme.CreateRect(name, parent);
            var image = rect.gameObject.AddComponent<Image>();
            image.color = Color.white;
            image.raycastTarget = false;

            rect.anchorMin = anchorMin;
            rect.anchorMax = anchorMax;
            rect.sizeDelta = horizontal ? new Vector2(0f, 1.5f) : new Vector2(1.5f, 0f);
            rect.anchoredPosition = Vector2.zero;
        }

        private void Update()
        {
            _refreshTimer -= Time.unscaledDeltaTime;
            if (_refreshTimer <= 0f)
            {
                _refreshTimer = 0.4f;
                Redraw();
            }
            UpdateViewBox();
        }

        /// <summary>Rasterises the map. One pixel per tile.</summary>
        public void Redraw()
        {
            if (_grid == null || _pixels == null) return;

            for (int z = 0; z < _size; z++)
            {
                for (int x = 0; x < _size; x++)
                {
                    int index = z * _size + x;

                    if (x >= _grid.Width || z >= _grid.Depth)
                    {
                        _pixels[index] = new Color32(0, 0, 0, 0);
                        continue;
                    }

                    _pixels[index] = PixelFor(new Coord(x, z));
                }
            }

            _texture.SetPixels32(_pixels);
            _texture.Apply(false, false);
        }

        private Color32 PixelFor(Coord c)
        {
            Tile t = _grid.Get(c);
            Color color;

            if (t.IsWater)
            {
                float depth = Mathf.Clamp01(_grid.WaterDepthAt(c.X, c.Z) / 4f);
                color = Color.Lerp(Palette.WaterShallow, Palette.WaterDeep, depth);
            }
            else
            {
                switch (t.Terrain)
                {
                    case TerrainType.Beach: color = Palette.Sand; break;
                    case TerrainType.Rock: color = Palette.Rock; break;
                    case TerrainType.Snow: color = Palette.Snow; break;
                    case TerrainType.Forest: color = Palette.LeafPine; break;
                    case TerrainType.Meadow: color = Palette.GrassHigh; break;
                    case TerrainType.Riverbank: color = Color.Lerp(Palette.GrassHigh, Palette.SoilRich, 0.3f); break;
                    default: color = Palette.GrassLow; break;
                }

                // Shade by height so the terrain reads as terrain, not a flat colour field.
                float shade = Mathf.InverseLerp(-4f, 26f, t.Height);
                color = Color.Lerp(Palette.Shade(color, 0.25f), Palette.Tint(color, 0.18f), shade);
            }

            // Roads and buildings sit on top.
            if (_roads != null && _roads.HasRoad(c))
                color = Palette.Asphalt;

            if (t.BuildingId >= 0 && _buildings != null)
            {
                BuildingInstance b = _buildings.GetById(t.BuildingId);
                if (b != null)
                {
                    color = b.IsComplete
                        ? ColorVision.Adapt(b.Def.IconColor, AccessibilitySettings.Instance.ColorMode)
                        : Palette.Concrete;
                    if (b.OnFire) color = Palette.UiDanger;
                }
            }
            else if (t.Zone != ZoneType.None)
            {
                Color zoneColor = ZoneSystem.ZoneColor(t.Zone, AccessibilitySettings.Instance.ColorMode);
                color = Color.Lerp(color, zoneColor, 0.45f);
            }

            // The active data overlay washes over everything.
            if (OverlayProvider != null)
            {
                Color overlay = OverlayProvider(c);
                if (overlay.a > 0.01f) color = Color.Lerp(color, overlay, overlay.a);
            }

            color.a = 1f;
            return color;
        }

        /// <summary>Draws the camera's ground footprint as an outline.</summary>
        private void UpdateViewBox()
        {
            if (_camera == null || _viewBox == null || _rect == null) return;

            Vector3 centre = GroundPointAt(0.5f, 0.5f);
            Vector3 corner = GroundPointAt(0.05f, 0.05f);

            float halfWidth = Mathf.Abs(centre.x - corner.x);
            float halfDepth = Mathf.Abs(centre.z - corner.z);

            float pixelsPerTile = _rect.rect.width / _size;

            _viewBox.sizeDelta = new Vector2(
                Mathf.Clamp(halfWidth * 2f * pixelsPerTile, 6f, _rect.rect.width),
                Mathf.Clamp(halfDepth * 2f * pixelsPerTile, 6f, _rect.rect.height));

            _viewBox.anchoredPosition = new Vector2(centre.x * pixelsPerTile, centre.z * pixelsPerTile);
        }

        private Vector3 GroundPointAt(float viewportX, float viewportY)
        {
            Ray ray = _camera.ViewportPointToRay(new Vector3(viewportX, viewportY, 0f));
            var plane = new Plane(Vector3.up, Vector3.zero);
            float distance;
            if (plane.Raycast(ray, out distance) && distance < 2000f) return ray.GetPoint(distance);
            return _camera.transform.position;
        }

        // ---- Interaction -------------------------------------------------------------

        public void OnPointerClick(PointerEventData eventData)
        {
            Focus(eventData);
        }

        public void OnDrag(PointerEventData eventData)
        {
            Focus(eventData);
        }

        private void Focus(PointerEventData eventData)
        {
            Vector2 local;
            if (!RectTransformUtility.ScreenPointToLocalPointInRectangle(
                    _rect, eventData.position, eventData.pressEventCamera, out local)) return;

            // Local point is relative to the centre; shift to 0..1 across the map.
            Vector2 normalised = new Vector2(
                (local.x / _rect.rect.width) + 0.5f,
                (local.y / _rect.rect.height) + 0.5f);

            var target = new Coord(
                Mathf.Clamp(Mathf.RoundToInt(normalised.x * _size), 0, _grid.Width - 1),
                Mathf.Clamp(Mathf.RoundToInt(normalised.y * _size), 0, _grid.Depth - 1));

            if (FocusRequested != null) FocusRequested(target);
            Announcer.Say("Camera moved to " + target.X + ", " + target.Z, AnnouncePriority.Polite);
        }
    }
}
