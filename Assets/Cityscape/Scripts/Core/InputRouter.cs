using System.Collections.Generic;
using UnityEngine;
using UnityEngine.EventSystems;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Persistence;
using Cityscape.UI;
using Cityscape.Util;

namespace Cityscape.Core
{
    /// <summary>
    /// Keyboard, mouse and gamepad, routed to the camera, the build tools and the wheel.
    ///
    /// Uses Unity's legacy Input so the project has no package dependencies; the axis names are
    /// the stock ones that exist in every new project. Every binding is listed in
    /// <see cref="DescribeControls"/>, which the help panel and the screen reader both read, so
    /// the controls are never only discoverable by experiment.
    /// </summary>
    public sealed class InputRouter : MonoBehaviour
    {
        private CameraRig _camera;
        private PlacementController _placement;
        private RadialPicker _picker;
        private BuildToolbar _toolbar;
        private OptionsPanel _options;
        private GameClock _clock;
        private HudPanel _hud;

        /// <summary>Set by the bootstrap. Both may be null if saving is unavailable.</summary>
        public SaveLoadPanel SavePanel;
        public SaveSystem Saves;

        /// <summary>Builds the wheel's contents on demand - set by the bootstrap.</summary>
        public System.Func<List<RadialOption>> BuildWheelProvider;
        public System.Func<List<RadialOption>> OverlayWheelProvider;
        public System.Func<List<RadialOption>> CropWheelProvider;

        private bool _wheelHeldOpen;
        private Vector3 _dragAnchorWorld;
        private bool _draggingCamera;

        public KeyCode BuildWheelKey = KeyCode.Q;
        public KeyCode OverlayWheelKey = KeyCode.Tab;
        public KeyCode CropWheelKey = KeyCode.F;

        public void Initialise(CameraRig camera, PlacementController placement, RadialPicker picker,
                               BuildToolbar toolbar, OptionsPanel options, GameClock clock, HudPanel hud)
        {
            _camera = camera;
            _placement = placement;
            _picker = picker;
            _toolbar = toolbar;
            _options = options;
            _clock = clock;
            _hud = hud;
        }

        private void Update()
        {
            float dt = Time.unscaledDeltaTime;

            if (_picker != null && _picker.IsOpen)
            {
                UpdateWheelInput();
                return;   // the wheel is modal
            }

            UpdateCamera(dt);
            UpdateTools();
            UpdateGlobalKeys();
        }

        // ---- Camera -----------------------------------------------------------------

        private void UpdateCamera(float dt)
        {
            Vector2 pan = Vector2.zero;

            if (Input.GetKey(KeyCode.W) || Input.GetKey(KeyCode.UpArrow)) pan.y += 1f;
            if (Input.GetKey(KeyCode.S) || Input.GetKey(KeyCode.DownArrow)) pan.y -= 1f;
            if (Input.GetKey(KeyCode.A) || Input.GetKey(KeyCode.LeftArrow)) pan.x -= 1f;
            if (Input.GetKey(KeyCode.D) || Input.GetKey(KeyCode.RightArrow)) pan.x += 1f;

            // Left stick, if a controller is attached.
            pan.x += ReadAxis("Horizontal");
            pan.y += ReadAxis("Vertical");

            _camera.Pan(pan, dt);

            // Rotation: Q and E are taken by the wheel, so rotation sits on the comma and
            // period keys and the shoulder buttons.
            float rotate = 0f;
            if (Input.GetKey(KeyCode.Comma)) rotate -= 1f;
            if (Input.GetKey(KeyCode.Period)) rotate += 1f;
            _camera.Rotate(rotate, dt);

            if (Input.GetKeyDown(KeyCode.LeftBracket)) _camera.SnapRotation(-1);
            if (Input.GetKeyDown(KeyCode.RightBracket)) _camera.SnapRotation(1);

            // Zoom towards the cursor.
            float scroll = Input.GetAxis("Mouse ScrollWheel") * 10f;
            if (Mathf.Abs(scroll) > 0.001f && !IsPointerOverUi())
            {
                Vector3 point;
                if (_camera.TryGetCursorGroundPoint(out point)) _camera.Zoom(scroll, point);
                else _camera.Zoom(scroll);
            }

            if (Input.GetKey(KeyCode.PageUp)) _camera.Zoom(dt * 4f);
            if (Input.GetKey(KeyCode.PageDown)) _camera.Zoom(-dt * 4f);

            // Middle-mouse drag pans the map directly.
            if (Input.GetMouseButtonDown(2))
            {
                Vector3 point;
                if (_camera.TryGetCursorGroundPoint(out point))
                {
                    _dragAnchorWorld = point;
                    _draggingCamera = true;
                }
            }
            if (Input.GetMouseButtonUp(2)) _draggingCamera = false;

            if (_draggingCamera)
            {
                Vector3 point;
                if (_camera.TryGetCursorGroundPoint(out point))
                    _camera.PanByWorldDelta(point - _dragAnchorWorld);
            }
        }

        private static float ReadAxis(string axis)
        {
            // Not every project has every axis configured; failing softly beats throwing.
            try { return Input.GetAxis(axis); }
            catch (System.Exception) { return 0f; }
        }

        // ---- Tools ---------------------------------------------------------------------

        private void UpdateTools()
        {
            if (IsPointerOverUi()) return;

            if (Input.GetMouseButtonDown(0)) _placement.BeginDrag();
            if (Input.GetMouseButtonUp(0)) _placement.EndDrag();

            if (Input.GetMouseButtonDown(1))
            {
                _placement.Cancel();
                if (_toolbar != null) _toolbar.ClearTool();
            }

            if (Input.GetKeyDown(KeyCode.R)) _placement.RotateTool(1);
            if (Input.GetKeyDown(KeyCode.T)) _placement.RotateTool(-1);

            // Sow the field under the cursor.
            if (Input.GetKeyDown(KeyCode.Return) || Input.GetKeyDown(KeyCode.KeypadEnter))
                _placement.SowFieldAtCursor();
        }

        private void UpdateGlobalKeys()
        {
            // ---- Wheels -----------------------------------------------------
            if (Input.GetKeyDown(BuildWheelKey)) OpenWheel(BuildWheelProvider, "Build");
            if (Input.GetKeyDown(OverlayWheelKey)) OpenWheel(OverlayWheelProvider, "Data view");
            if (Input.GetKeyDown(CropWheelKey)) OpenWheel(CropWheelProvider, "Crops");

            // ---- Speed ------------------------------------------------------
            if (Input.GetKeyDown(KeyCode.Space)) _clock.TogglePause();
            if (Input.GetKeyDown(KeyCode.Alpha1) && !Input.GetKey(KeyCode.LeftShift)) _clock.SpeedIndex = 1;
            if (Input.GetKeyDown(KeyCode.Alpha2) && !Input.GetKey(KeyCode.LeftShift)) _clock.SpeedIndex = 2;
            if (Input.GetKeyDown(KeyCode.Alpha3) && !Input.GetKey(KeyCode.LeftShift)) _clock.SpeedIndex = 3;

            // ---- Panels -----------------------------------------------------
            if (Input.GetKeyDown(KeyCode.Escape))
            {
                if (SavePanel != null && SavePanel.IsOpen) SavePanel.Hide();
                else if (_options != null && _options.IsOpen) _options.Hide();
                else if (_placement.ActiveTool != null)
                {
                    _placement.Cancel();
                    if (_toolbar != null) _toolbar.ClearTool();
                }
                else if (_options != null) _options.Show();
            }

            if (Input.GetKeyDown(KeyCode.O) && Input.GetKey(KeyCode.LeftControl))
                if (_options != null) _options.Toggle();

            // ---- Saving -------------------------------------------------------
            if (Input.GetKeyDown(KeyCode.F5) && Saves != null)
            {
                if (Saves.QuickSave()) Announcer.Say("Quick-saved", AnnouncePriority.Normal);
            }

            if (Input.GetKeyDown(KeyCode.F9) && Saves != null) Saves.QuickLoad();

            if (Input.GetKeyDown(KeyCode.S) && Input.GetKey(KeyCode.LeftControl) && SavePanel != null)
                SavePanel.Toggle();

            // ---- Accessibility shortcuts -------------------------------------------
            // A spoken summary of the city on demand, which is how a screen-reader player
            // checks on things without hunting through panels.
            if (Input.GetKeyDown(KeyCode.H) && _hud != null)
                Announcer.Say(_hud.SpokenSummary(), AnnouncePriority.Assertive);

            if (Input.GetKeyDown(KeyCode.Slash))
                Announcer.Say(DescribeControls(), AnnouncePriority.Assertive);

            // Quick UI scaling, because a player who cannot read the menu cannot reach the
            // setting that makes the menu readable.
            if (Input.GetKey(KeyCode.LeftControl) && Input.GetKeyDown(KeyCode.Equals))
            {
                AccessibilitySettings.Instance.UiScale += 0.1f;
                Announcer.Say("Interface size " + AccessibilitySettings.Instance.UiScale.ToString("0.0"), AnnouncePriority.Normal);
            }
            if (Input.GetKey(KeyCode.LeftControl) && Input.GetKeyDown(KeyCode.Minus))
            {
                AccessibilitySettings.Instance.UiScale -= 0.1f;
                Announcer.Say("Interface size " + AccessibilitySettings.Instance.UiScale.ToString("0.0"), AnnouncePriority.Normal);
            }
        }

        // ---- The wheel -----------------------------------------------------------------

        private void OpenWheel(System.Func<List<RadialOption>> provider, string title)
        {
            if (provider == null || _picker == null) return;

            List<RadialOption> options = provider();
            if (options == null || options.Count == 0) return;

            _picker.Open(options, Input.mousePosition, title);
            _wheelHeldOpen = !AccessibilitySettings.Instance.StickyMenus;
        }

        /// <summary>
        /// While the wheel is open: aim with the mouse or the right stick, step with the arrow
        /// keys, confirm on release or click, cancel with Escape.
        /// </summary>
        private void UpdateWheelInput()
        {
            Vector2 stick = new Vector2(ReadAxis("Horizontal"), ReadAxis("Vertical"));
            _picker.UpdateAim(Input.mousePosition, stick);

            if (Input.GetKeyDown(KeyCode.RightArrow) || Input.GetKeyDown(KeyCode.D)) _picker.StepSelection(1);
            if (Input.GetKeyDown(KeyCode.LeftArrow) || Input.GetKeyDown(KeyCode.A)) _picker.StepSelection(-1);
            if (Input.GetKeyDown(KeyCode.DownArrow) || Input.GetKeyDown(KeyCode.S)) _picker.StepSelection(1);
            if (Input.GetKeyDown(KeyCode.UpArrow) || Input.GetKeyDown(KeyCode.W)) _picker.StepSelection(-1);

            for (int i = 1; i <= 9; i++)
            {
                if (Input.GetKeyDown(KeyCode.Alpha0 + i))
                {
                    if (_picker.SelectByShortcut(i.ToString())) return;
                }
            }

            if (Input.GetKeyDown(KeyCode.Escape) || Input.GetMouseButtonDown(1))
            {
                if (!_picker.GoBack()) _picker.Cancel();
                _wheelHeldOpen = false;
                return;
            }

            if (Input.GetKeyDown(KeyCode.Backspace))
            {
                _picker.GoBack();
                return;
            }

            if (AccessibilitySettings.Instance.StickyMenus)
            {
                // Click or Enter chooses.
                if (Input.GetMouseButtonDown(0) || Input.GetKeyDown(KeyCode.Return) || Input.GetKeyDown(KeyCode.KeypadEnter))
                    _picker.Confirm();
                return;
            }

            // Hold mode: releasing the key that opened it confirms.
            if (_wheelHeldOpen)
            {
                bool released = !Input.GetKey(BuildWheelKey)
                             && !Input.GetKey(OverlayWheelKey)
                             && !Input.GetKey(CropWheelKey);

                if (released)
                {
                    _wheelHeldOpen = false;
                    _picker.Confirm();
                }
            }
            else if (Input.GetMouseButtonDown(0) || Input.GetKeyDown(KeyCode.Return))
            {
                _picker.Confirm();
            }
        }

        private static bool IsPointerOverUi()
        {
            return EventSystem.current != null && EventSystem.current.IsPointerOverGameObject();
        }

        /// <summary>
        /// The full control list, in plain words. Read aloud by the announcer on "/" and shown
        /// in the help panel, so nothing is hidden behind muscle memory.
        /// </summary>
        public string DescribeControls()
        {
            return
                "Controls. " +
                "Move the camera with W A S D or the arrow keys. " +
                "Zoom with the mouse wheel, or Page Up and Page Down. " +
                "Rotate with comma and full stop; square brackets snap by forty-five degrees. " +
                "Hold middle mouse to drag the map. " +
                "Hold Q for the build wheel, Tab for data views, F for crops. " +
                "In a wheel, aim with the mouse or step with the arrow keys, then release to choose, " +
                "or turn on sticky menus to click instead. " +
                "Left click places, drag to lay roads and paint zones, right click cancels. " +
                "R and T rotate the building. Enter sows the field under the cursor. " +
                "Space pauses, 1 2 and 3 set speed. " +
                "F5 quick-saves and F9 quick-loads; Control S opens the save screen. " +
                "H reads out the state of the city. Escape opens options. " +
                "Control plus and Control minus resize the interface.";
        }
    }
}
