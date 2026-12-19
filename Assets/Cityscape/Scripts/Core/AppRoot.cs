using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Persistence;
using Cityscape.UI;
using Cityscape.UI.Retro;
using Cityscape.World;

namespace Cityscape.Core
{
    /// <summary>
    /// Owns the application: the front end first, a city only when one is asked for.
    ///
    /// This used to be <see cref="GameBootstrap"/>'s job, and the world was generated the
    /// instant the game started. Putting the menu in front means the map settings can be chosen
    /// before anything is generated - and, usefully, that loading a save can build a map of
    /// exactly the right dimensions rather than refusing because the running one is a different
    /// size.
    /// </summary>
    public sealed class AppRoot : MonoBehaviour
    {
        public static AppRoot Instance { get; private set; }

        private Canvas _menuCanvas;
        private Camera _menuCamera;
        private MainMenu _menu;
        private OptionsPanel _options;
        private Tooltip _tooltip;
        private AudioDirector _menuAudio;

        private GameBootstrap _game;

        /// <summary>Set false to boot straight into a city, which is handy while developing.</summary>
        public bool ShowMenuOnStart = true;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        private static void Boot()
        {
            if (FindObjectOfType<AppRoot>() != null) return;
            if (FindObjectOfType<GameBootstrap>() != null) return;   // a scene that starts in-game

            var go = new GameObject("Cityscape");
            go.AddComponent<AppRoot>();
        }

        private void Awake()
        {
            Instance = this;
            Application.targetFrameRate = 60;

            EnsureEventSystem();
            CreateMenuCamera();
            CreateMenuUi();

            if (ShowMenuOnStart) _menu.Show(false);
            else StartNewCity(new NewCityRequest());
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        private void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;

            var go = new GameObject("EventSystem");
            go.transform.SetParent(transform, false);
            go.AddComponent<EventSystem>();
            go.AddComponent<StandaloneInputModule>();
        }

        /// <summary>
        /// A camera for the menu. An overlay canvas draws without one, but Unity complains if
        /// nothing is rendering, and the audio listener has to live somewhere.
        /// </summary>
        private void CreateMenuCamera()
        {
            var go = new GameObject("Menu Camera");
            go.transform.SetParent(transform, false);

            _menuCamera = go.AddComponent<Camera>();
            _menuCamera.clearFlags = CameraClearFlags.SolidColor;
            _menuCamera.backgroundColor = RetroTheme.DeepSpace;
            _menuCamera.cullingMask = 0;                 // the menu is all UI
            _menuCamera.depth = -10;

            if (FindObjectOfType<AudioListener>() == null) go.AddComponent<AudioListener>();
        }

        private void CreateMenuUi()
        {
            var canvasGo = new GameObject("Menu Canvas");
            canvasGo.transform.SetParent(transform, false);

            _menuCanvas = canvasGo.AddComponent<Canvas>();
            _menuCanvas.renderMode = RenderMode.ScreenSpaceOverlay;
            _menuCanvas.sortingOrder = 100;              // always over the city

            var scaler = canvasGo.AddComponent<CanvasScaler>();
            scaler.uiScaleMode = CanvasScaler.ScaleMode.ConstantPixelSize;
            scaler.scaleFactor = 1f;

            canvasGo.AddComponent<GraphicRaycaster>();

            // The announcer is created here rather than by the game, so menu navigation is
            // announced before any city exists.
            var accessGo = new GameObject("Menu Accessibility");
            accessGo.transform.SetParent(transform, false);
            if (Announcer.Instance == null) accessGo.AddComponent<Announcer>();
            if (SoundCaptions.Instance == null) accessGo.AddComponent<SoundCaptions>();

            var audioGo = new GameObject("Menu Audio");
            audioGo.transform.SetParent(transform, false);
            _menuAudio = audioGo.AddComponent<AudioDirector>();
            _menuAudio.InitialiseForMenu();

            _tooltip = canvasGo.AddComponent<Tooltip>();
            _tooltip.Build(canvasGo.transform);

            UiButton.Audio = _menuAudio;
            UiButton.TooltipView = _tooltip;

            _options = canvasGo.AddComponent<OptionsPanel>();
            _options.Audio = _menuAudio;
            _options.Build(canvasGo.transform);

            var announcerView = canvasGo.AddComponent<AnnouncerView>();
            announcerView.Build(canvasGo.transform);

            _menu = canvasGo.AddComponent<MainMenu>();
            _menu.Audio = _menuAudio;
            _menu.Build(canvasGo.transform);

            _menu.StartRequested = StartNewCity;
            _menu.LoadRequested = LoadCity;
            _menu.SettingsRequested = () => _options.Show();
            _menu.QuitRequested = Quit;
        }

        // ---- Starting and stopping a city --------------------------------------------

        public void StartNewCity(NewCityRequest request)
        {
            if (request == null) request = new NewCityRequest();

            TearDownGame();

            _menu.StopMusic();
            _menu.Dismiss();
            SetMenuCameraActive(false);

            _game = CreateGame(request.Terrain, request.StartingFunds, request.DisasterFrequency);

            if (_game != null && _game.Save != null)
                _game.Save.CityName = request.CityName;

            Announcer.Say("City started. Press slash for the controls.", AnnouncePriority.Assertive);
        }

        /// <summary>
        /// Loads a save, building a map with the dimensions the save was made at. This is why the
        /// menu owns startup: a running game cannot change its own grid size.
        /// </summary>
        public void LoadCity(string path)
        {
            SaveHeader header = SaveFormat.ReadHeader(path);
            if (header == null)
            {
                Announcer.Say("That save could not be read", AnnouncePriority.Assertive);
                if (_menuAudio != null) _menuAudio.PlayUi(SoundId.MenuDenied);
                return;
            }

            TearDownGame();

            _menu.StopMusic();
            _menu.Dismiss();
            SetMenuCameraActive(false);

            // Generate a throwaway map of the right size; the save overwrites every tile of it a
            // moment later. Matching the seed means the few things the save does not store, such
            // as untouched map edges, still look right.
            var terrain = new TerrainSettings
            {
                Seed = header.Seed == 0 ? 1 : header.Seed,
                Width = header.MapWidth,
                Depth = header.MapDepth
            };

            _game = CreateGame(terrain, 0, 1f);
            if (_game == null) return;

            if (!_game.Save.LoadFromPath(path))
            {
                Announcer.Say("Loading failed. Returning to the menu.", AnnouncePriority.Assertive);
                ReturnToMenu();
            }
        }

        private GameBootstrap CreateGame(TerrainSettings terrain, int startingFunds, float disasterFrequency)
        {
            var go = new GameObject("City");
            go.transform.SetParent(transform, false);

            // Created inactive so the settings are in place before Awake runs and generates
            // a map from them.
            go.SetActive(false);

            var bootstrap = go.AddComponent<GameBootstrap>();
            bootstrap.Terrain = terrain;
            bootstrap.StartingFunds = startingFunds;
            bootstrap.DisasterFrequency = disasterFrequency;
            bootstrap.MainMenuRequested = ReturnToMenu;

            go.SetActive(true);
            return bootstrap;
        }

        /// <summary>Returns to the menu with the city still running behind it.</summary>
        public void ReturnToMenu()
        {
            SetMenuCameraActive(_game == null);
            _menu.Show(_game != null);
        }

        /// <summary>Destroys the running city entirely.</summary>
        public void AbandonCity()
        {
            TearDownGame();
            SetMenuCameraActive(true);
            _menu.Show(false);
        }

        private void TearDownGame()
        {
            if (_game == null) return;
            Destroy(_game.gameObject);
            _game = null;
        }

        private void SetMenuCameraActive(bool active)
        {
            if (_menuCamera != null) _menuCamera.gameObject.SetActive(active);
        }

        public void Quit()
        {
            Announcer.Say("Goodbye", AnnouncePriority.Normal);
            AccessibilitySettings.Instance.Save();

#if UNITY_EDITOR
            UnityEditor.EditorApplication.isPlaying = false;
#else
            Application.Quit();
#endif
        }

        public GameBootstrap Game { get { return _game; } }
        public MainMenu Menu { get { return _menu; } }
    }
}
