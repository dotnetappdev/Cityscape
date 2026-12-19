using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Core
{
    /// <summary>
    /// The city-builder camera: pan, zoom, rotate, tilt.
    ///
    /// It zooms towards the cursor rather than the screen centre, tilts automatically as it
    /// descends so a low camera looks along the street rather than down at the roofs, and stays
    /// inside the map. Every speed goes through the accessibility camera multiplier.
    /// </summary>
    public sealed class CameraRig : MonoBehaviour
    {
        public Camera Camera { get; private set; }

        private WorldGrid _grid;
        private Transform _pivot;

        // ---- Current and target state. Everything is smoothed towards the target. ----
        private Vector3 _focus;
        private Vector3 _targetFocus;
        private float _distance = 70f;
        private float _targetDistance = 70f;
        private float _yaw = 45f;
        private float _targetYaw = 45f;
        private float _pitch = 50f;

        public float MinDistance = 12f;
        public float MaxDistance = 320f;
        public float PanSpeed = 42f;
        public float RotateSpeed = 110f;
        public float ZoomSpeed = 24f;
        public float EdgeScrollMargin = 8f;
        public bool EdgeScrollEnabled = true;

        private float _shakeAmount;
        private Vector3 _shakeOffset;

        public void Initialise(WorldGrid grid, Coord startTile)
        {
            _grid = grid;

            var pivotGo = new GameObject("Camera Pivot");
            pivotGo.transform.SetParent(transform, false);
            _pivot = pivotGo.transform;

            var cameraGo = new GameObject("Main Camera");
            cameraGo.tag = "MainCamera";
            cameraGo.transform.SetParent(_pivot, false);

            Camera = cameraGo.AddComponent<Camera>();
            Camera.clearFlags = CameraClearFlags.Skybox;
            Camera.fieldOfView = 55f;
            Camera.nearClipPlane = 0.3f;
            Camera.farClipPlane = 1200f;
            Camera.depthTextureMode = DepthTextureMode.Depth;   // the water shader needs this

            // The menu camera already carries one; two listeners makes Unity complain and
            // halves the volume.
            if (FindObjectOfType<AudioListener>() == null) cameraGo.AddComponent<AudioListener>();

            _focus = GridMath.TileCenter(startTile, grid.Get(startTile).Height);
            _targetFocus = _focus;
            ApplyImmediately();
        }

        /// <summary>Jumps the camera somewhere, used by the minimap and notifications.</summary>
        public void FocusOn(Coord tile, bool instant = false)
        {
            if (!_grid.InBounds(tile)) return;

            _targetFocus = GridMath.TileCenter(tile, _grid.Get(tile).Height);
            if (instant)
            {
                _focus = _targetFocus;
                ApplyImmediately();
            }
        }

        public void FocusOn(Vector3 worldPosition, bool instant = false)
        {
            _targetFocus = worldPosition;
            if (instant)
            {
                _focus = _targetFocus;
                ApplyImmediately();
            }
        }

        // ---- Input entry points, called by the input router -------------------------------

        /// <summary>Pan in screen-relative directions, normalised so diagonals are not faster.</summary>
        public void Pan(Vector2 input, float deltaTime)
        {
            if (input.sqrMagnitude < 0.0001f) return;
            if (input.sqrMagnitude > 1f) input.Normalize();

            // Scale with distance so panning feels the same zoomed in or out.
            float speed = PanSpeed * AccessibilitySettings.Instance.CameraSpeedScale
                        * Mathf.Lerp(0.35f, 2.4f, Mathf.InverseLerp(MinDistance, MaxDistance, _distance));

            Vector3 forward = Quaternion.Euler(0f, _yaw, 0f) * Vector3.forward;
            Vector3 right = Quaternion.Euler(0f, _yaw, 0f) * Vector3.right;

            _targetFocus += (forward * input.y + right * input.x) * speed * deltaTime;
            ClampFocus();
        }

        /// <summary>Drag-pan, in world units rather than per-second speed.</summary>
        public void PanByWorldDelta(Vector3 worldDelta)
        {
            _targetFocus -= worldDelta;
            _focus -= worldDelta;
            ClampFocus();
            ApplyImmediately();
        }

        public void Rotate(float input, float deltaTime)
        {
            if (Mathf.Abs(input) < 0.001f) return;
            _targetYaw += input * RotateSpeed * AccessibilitySettings.Instance.CameraSpeedScale * deltaTime;
        }

        /// <summary>Snaps to the nearest 45 degrees, which players use constantly to square up.</summary>
        public void SnapRotation(int direction)
        {
            float step = 45f;
            _targetYaw = Mathf.Round((_targetYaw + step * direction) / step) * step;
            Announcer.Say("Rotated to " + Mathf.RoundToInt(Mathf.Repeat(_targetYaw, 360f)) + " degrees", AnnouncePriority.Polite);
        }

        /// <summary>
        /// Zoom. When a cursor ray is supplied the focus slides towards whatever is under the
        /// pointer, so zooming in on a building actually keeps that building on screen.
        /// </summary>
        public void Zoom(float input, Vector3? cursorWorldPoint = null)
        {
            if (Mathf.Abs(input) < 0.0001f) return;

            float before = _targetDistance;
            float factor = Mathf.Exp(-input * 0.22f);
            _targetDistance = Mathf.Clamp(_targetDistance * factor, MinDistance, MaxDistance);

            if (cursorWorldPoint.HasValue && before > 0.01f)
            {
                float t = 1f - _targetDistance / before;
                _targetFocus = Vector3.Lerp(_targetFocus, cursorWorldPoint.Value, Mathf.Clamp01(t * 0.85f));
                ClampFocus();
            }
        }

        /// <summary>A short shake, used for demolition and nearby lightning.</summary>
        public void Shake(float amount)
        {
            if (AccessibilitySettings.Instance.ReduceMotion) return;
            _shakeAmount = Mathf.Max(_shakeAmount, amount);
        }

        private void ClampFocus()
        {
            if (_grid == null) return;
            _targetFocus.x = Mathf.Clamp(_targetFocus.x, 0f, _grid.Width);
            _targetFocus.z = Mathf.Clamp(_targetFocus.z, 0f, _grid.Depth);
        }

        private void LateUpdate()
        {
            float dt = Time.unscaledDeltaTime;

            if (EdgeScrollEnabled) HandleEdgeScroll(dt);

            // Follow the terrain so the camera rides over hills.
            if (_grid != null)
                _targetFocus.y = _grid.SampleHeight(_targetFocus.x, _targetFocus.z);

            bool instant = AccessibilitySettings.Instance.ReduceMotion;
            float sharpness = instant ? 100f : 9f;

            _focus = Easing.Approach(_focus, _targetFocus, sharpness, dt);
            _distance = Easing.Approach(_distance, _targetDistance, sharpness, dt);
            _yaw = Mathf.LerpAngle(_yaw, _targetYaw, 1f - Mathf.Exp(-sharpness * dt));

            // Tilt down when high up, level out when low - looks right at both ends.
            float zoom01 = Mathf.InverseLerp(MinDistance, MaxDistance, _distance);
            _pitch = Mathf.Lerp(22f, 62f, zoom01);

            UpdateShake(dt);
            Apply();
        }

        private void HandleEdgeScroll(float dt)
        {
            if (!Application.isFocused) return;

            Vector3 mouse = Input.mousePosition;
            if (mouse.x < 0f || mouse.y < 0f || mouse.x > Screen.width || mouse.y > Screen.height) return;

            Vector2 input = Vector2.zero;
            float margin = EdgeScrollMargin * UiTheme_Scale();

            if (mouse.x <= margin) input.x -= 1f;
            else if (mouse.x >= Screen.width - margin) input.x += 1f;

            if (mouse.y <= margin) input.y -= 1f;
            else if (mouse.y >= Screen.height - margin) input.y += 1f;

            if (input.sqrMagnitude > 0.0001f) Pan(input, dt);
        }

        /// <summary>Edge-scroll margin scales with the UI so it stays reachable at any size.</summary>
        private static float UiTheme_Scale()
        {
            return AccessibilitySettings.Instance.UiScale;
        }

        private void UpdateShake(float dt)
        {
            if (_shakeAmount <= 0.001f)
            {
                _shakeOffset = Vector3.zero;
                return;
            }

            _shakeOffset = new Vector3(
                (Random.value * 2f - 1f),
                (Random.value * 2f - 1f) * 0.6f,
                (Random.value * 2f - 1f)) * _shakeAmount * 0.35f;

            _shakeAmount = Mathf.MoveTowards(_shakeAmount, 0f, dt * 3.4f);
        }

        private void Apply()
        {
            _pivot.position = _focus + _shakeOffset;
            _pivot.rotation = Quaternion.Euler(_pitch, _yaw, 0f);
            Camera.transform.localPosition = new Vector3(0f, 0f, -_distance);
            Camera.transform.localRotation = Quaternion.identity;
        }

        private void ApplyImmediately()
        {
            _distance = _targetDistance;
            _yaw = _targetYaw;
            Apply();
        }

        /// <summary>Restores the view from a save, so loading puts you back where you were looking.</summary>
        public void RestoreView(float x, float z, float yaw, float distance)
        {
            _targetFocus = new Vector3(x, 0f, z);
            if (_grid != null) _targetFocus.y = _grid.SampleHeight(x, z);
            _focus = _targetFocus;

            _targetYaw = yaw;
            _targetDistance = Mathf.Clamp(distance, MinDistance, MaxDistance);
            ClampFocus();
            ApplyImmediately();
        }

        /// <summary>Current view, for the save system.</summary>
        public void CaptureView(out float x, out float z, out float yaw, out float distance)
        {
            x = _focus.x;
            z = _focus.z;
            yaw = _yaw;
            distance = _distance;
        }

        // ---- Picking -------------------------------------------------------------------

        /// <summary>
        /// Where the cursor meets the ground. Falls back to the terrain height plane when the
        /// ray misses a collider, which happens over water and off the edge of the map.
        /// </summary>
        public bool TryGetCursorGroundPoint(out Vector3 point)
        {
            Ray ray = Camera.ScreenPointToRay(Input.mousePosition);

            RaycastHit hit;
            if (Physics.Raycast(ray, out hit, 2000f))
            {
                point = hit.point;
                return true;
            }

            var plane = new Plane(Vector3.up, new Vector3(0f, _focus.y, 0f));
            float distance;
            if (plane.Raycast(ray, out distance) && distance < 2000f)
            {
                point = ray.GetPoint(distance);
                return true;
            }

            point = Vector3.zero;
            return false;
        }

        public bool TryGetCursorTile(out Coord tile)
        {
            Vector3 point;
            if (TryGetCursorGroundPoint(out point))
            {
                tile = GridMath.WorldToTile(point);
                return _grid.InBounds(tile);
            }
            tile = Coord.Invalid;
            return false;
        }

        /// <summary>Zoom level 0-1, used to decide how much detail to show.</summary>
        public float ZoomFraction
        {
            get { return Mathf.InverseLerp(MinDistance, MaxDistance, _distance); }
        }

        public Vector3 FocusPoint { get { return _focus; } }
        public float Yaw { get { return _yaw; } }
    }
}
