using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Audio;
using Cityscape.Persistence;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.UI.Retro
{
    /// <summary>Difficulty preset chosen on the new-city screen.</summary>
    public enum Difficulty
    {
        Relaxed = 0,
        Standard = 1,
        Demanding = 2
    }

    /// <summary>Everything the menu hands to the game when a city starts.</summary>
    public sealed class NewCityRequest
    {
        public TerrainSettings Terrain = new TerrainSettings();
        public int StartingFunds = 25000;
        public float DisasterFrequency = 1f;
        public string CityName = "NEW VALLEY";
    }

    /// <summary>
    /// The front end: an attract screen and the menus behind it, in the manner of an arcade
    /// cabinet of the mid eighties.
    ///
    /// Title over a synthwave horizon, a blinking PRESS ANY KEY, a keyboard-driven list, and a
    /// CRT pass over the lot. The period styling is skin-deep on purpose - the navigation is
    /// plain and linear, every row is announced, and all the screen effects can be switched off.
    /// </summary>
    public sealed class MainMenu : MonoBehaviour
    {
        private enum Page
        {
            Attract,
            Main,
            NewCity,
            LoadCity,
            Controls,
            Credits,
            ConfirmQuit
        }

        private RectTransform _root;
        private Image _backdrop;
        private Image _crt;
        private Image _title;
        private Image _subtitle;
        private Image _pressStart;
        private Image _heading;
        private Image _help;
        private Image _footer;
        private Image _version;
        private Image _panel;
        private MenuList _list;

        private Page _page = Page.Attract;
        private float _blinkTimer;
        private bool _blinkOn = true;
        private AudioSource _music;

        private readonly NewCityRequest _request = new NewCityRequest();
        private Difficulty _difficulty = Difficulty.Standard;
        private int _mapSizeIndex = 1;
        private SaveHeader[] _manualSlots;
        private SaveHeader[] _autoSlots;

        private static readonly int[] MapSizes = { 128, 192, 256 };
        private static readonly string[] MapSizeNames = { "SMALL", "MEDIUM", "LARGE" };
        private static readonly string[] EdgeNames = { "EAST", "NORTH", "WEST", "SOUTH" };

        public AudioDirector Audio;

        // ---- Handed in by the app root ------------------------------------------
        public System.Action<NewCityRequest> StartRequested;
        public System.Action<string> LoadRequested;
        public System.Action SettingsRequested;
        public System.Action QuitRequested;

        /// <summary>True when the player has a city running behind the menu.</summary>
        public bool GameInProgress;

        public void Build(Transform canvas)
        {
            _root = UiTheme.CreateRect("MainMenu", canvas);
            UiTheme.Stretch(_root);

            BuildBackdrop();
            BuildTitle();

            _panel = RetroTheme.CreateNeonPanel(_root, "Panel", RetroTheme.NeonPink);
            UiTheme.Anchor(_panel.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, -60f * RetroTheme.Scale),
                new Vector2(560f * RetroTheme.Scale, 300f * RetroTheme.Scale));

            _heading = RetroTheme.CreateLabel(_root, "Heading", " ", RetroTheme.SubtitleStyle());
            UiTheme.Anchor(_heading.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, 110f * RetroTheme.Scale),
                _heading.rectTransform.sizeDelta);

            var listGo = new GameObject("List", typeof(RectTransform));
            listGo.transform.SetParent(_root, false);
            _list = listGo.AddComponent<MenuList>();
            _list.Audio = Audio;
            _list.Build(_root);
            _list.SelectionChanged += entry => SetHelp(entry != null ? entry.Help : "");

            _help = RetroTheme.CreateLabel(_root, "Help", " ", RetroTheme.BodyStyle());
            UiTheme.Anchor(_help.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, -230f * RetroTheme.Scale),
                _help.rectTransform.sizeDelta);

            _footer = RetroTheme.CreateLabel(_root, "Footer", "ARROWS MOVE   ENTER SELECTS   ESC BACK",
                RetroTheme.FooterStyle());
            UiTheme.Anchor(_footer.rectTransform, new Vector2(0.5f, 0f), new Vector2(0.5f, 0f),
                new Vector2(0.5f, 0f), new Vector2(0f, 26f * RetroTheme.Scale),
                _footer.rectTransform.sizeDelta);

            _version = RetroTheme.CreateLabel(_root, "Version",
                "V0.4  " + (string.IsNullOrEmpty(Application.version) ? "DEV" : Application.version.ToUpperInvariant()),
                PixelFont.Style.Plain(RetroTheme.TextDim, Mathf.Max(1, Mathf.RoundToInt(2 * RetroTheme.Scale))));
            UiTheme.Anchor(_version.rectTransform, new Vector2(0f, 1f), new Vector2(0f, 1f),
                new Vector2(0f, 1f), new Vector2(16f, -16f), _version.rectTransform.sizeDelta);

            BuildCrt();
            SetupMusic();

            RetroTheme.ApplyAccessibility();
            AccessibilitySettings.Instance.Changed += OnAccessibilityChanged;

            GoTo(Page.Attract);
        }

        private void OnDestroy()
        {
            AccessibilitySettings.Instance.Changed -= OnAccessibilityChanged;
        }

        private void OnAccessibilityChanged()
        {
            RetroTheme.ApplyAccessibility();
            RetroTheme.ClearTextCache();
            Rebuild();
        }

        private void BuildBackdrop()
        {
            _backdrop = UiTheme.CreatePanel("Backdrop", _root, Color.white);
            UiTheme.Stretch(_backdrop.rectTransform);
            _backdrop.raycastTarget = false;

            Material material = RetroTheme.BackdropMaterial;
            if (material != null) _backdrop.material = material;
            else _backdrop.color = RetroTheme.DeepSpace;   // shader missing: plain dark field
        }

        private void BuildCrt()
        {
            _crt = UiTheme.CreatePanel("CRT", _root, Color.white);
            UiTheme.Stretch(_crt.rectTransform);
            _crt.raycastTarget = false;

            Material material = RetroTheme.CrtMaterial;
            if (material != null) _crt.material = material;
            else _crt.color = new Color(0f, 0f, 0f, 0f);

            _crt.transform.SetAsLastSibling();
        }

        private void BuildTitle()
        {
            _title = RetroTheme.CreateLabel(_root, "Title", "CITYSCAPE", RetroTheme.TitleStyle());
            UiTheme.Anchor(_title.rectTransform, new Vector2(0.5f, 1f), new Vector2(0.5f, 1f),
                new Vector2(0.5f, 1f), new Vector2(0f, -70f * RetroTheme.Scale),
                _title.rectTransform.sizeDelta);

            _subtitle = RetroTheme.CreateLabel(_root, "Subtitle", "A CITY BUILDING SIMULATION",
                RetroTheme.SubtitleStyle());
            UiTheme.Anchor(_subtitle.rectTransform, new Vector2(0.5f, 1f), new Vector2(0.5f, 1f),
                new Vector2(0.5f, 1f), new Vector2(0f, -70f * RetroTheme.Scale - _title.rectTransform.sizeDelta.y - 14f),
                _subtitle.rectTransform.sizeDelta);

            _pressStart = RetroTheme.CreateLabel(_root, "PressStart", "PRESS ANY KEY TO START",
                RetroTheme.MenuStyle(true));
            UiTheme.Anchor(_pressStart.rectTransform, new Vector2(0.5f, 0.5f), new Vector2(0.5f, 0.5f),
                new Vector2(0.5f, 0.5f), new Vector2(0f, -120f * RetroTheme.Scale),
                _pressStart.rectTransform.sizeDelta);
        }

        private void SetupMusic()
        {
            var go = new GameObject("Menu Music");
            go.transform.SetParent(transform, false);

            _music = go.AddComponent<AudioSource>();
            _music.clip = ProceduralAudio.Get(SoundId.MenuTheme);
            _music.loop = true;
            _music.spatialBlend = 0f;
            _music.volume = 0.42f;
            _music.Play();
        }

        // ---- Pages -------------------------------------------------------------------

        private void GoTo(Page page)
        {
            _page = page;

            bool attract = page == Page.Attract;
            _pressStart.gameObject.SetActive(attract);
            _panel.gameObject.SetActive(!attract);
            _heading.gameObject.SetActive(!attract);
            _help.gameObject.SetActive(!attract);
            _list.SetVisible(!attract);

            switch (page)
            {
                case Page.Attract: ShowAttract(); break;
                case Page.Main: ShowMain(); break;
                case Page.NewCity: ShowNewCity(); break;
                case Page.LoadCity: ShowLoadCity(); break;
                case Page.Controls: ShowControls(); break;
                case Page.Credits: ShowCredits(); break;
                case Page.ConfirmQuit: ShowConfirmQuit(); break;
            }
        }

        private void Rebuild()
        {
            GoTo(_page);
        }

        private void SetHeading(string text)
        {
            RetroTheme.SetLabel(_heading, text, RetroTheme.SubtitleStyle());
        }

        private void SetHelp(string text)
        {
            RetroTheme.SetLabel(_help, string.IsNullOrEmpty(text) ? " " : text, RetroTheme.BodyStyle());
        }

        private void ShowAttract()
        {
            Announcer.Say("Cityscape. Press any key to start.", AnnouncePriority.Assertive);
        }

        private void ShowMain()
        {
            SetHeading("MAIN MENU");

            var entries = new List<MenuEntry>();

            if (GameInProgress)
            {
                entries.Add(new MenuEntry
                {
                    Label = "RESUME CITY",
                    Help = "GO BACK TO THE CITY YOU ARE BUILDING",
                    Activate = Dismiss
                });
            }

            entries.Add(new MenuEntry
            {
                Label = "NEW CITY",
                Help = "CHOOSE A MAP AND BEGIN",
                Activate = () => GoTo(Page.NewCity)
            });

            entries.Add(new MenuEntry
            {
                Label = "LOAD CITY",
                Help = "CONTINUE A SAVED CITY",
                Activate = () => GoTo(Page.LoadCity),
                Enabled = HasAnySave
            });

            entries.Add(new MenuEntry
            {
                Label = "SETTINGS",
                Help = "DISPLAY, SOUND AND ACCESSIBILITY",
                Activate = () => { if (SettingsRequested != null) SettingsRequested(); }
            });

            entries.Add(new MenuEntry
            {
                Label = "CONTROLS",
                Help = "EVERY KEY, LISTED",
                Activate = () => GoTo(Page.Controls)
            });

            entries.Add(new MenuEntry
            {
                Label = "CREDITS",
                Help = "HOW THIS WAS MADE",
                Activate = () => GoTo(Page.Credits)
            });

            entries.Add(new MenuEntry
            {
                Label = "QUIT",
                Help = "LEAVE THE GAME",
                Activate = () => GoTo(Page.ConfirmQuit)
            });

            _list.SetEntries(entries);
        }

        private bool HasAnySave()
        {
            SaveHeader[] manual = ListManual();
            for (int i = 0; i < manual.Length; i++) if (manual[i] != null) return true;

            SaveHeader[] autos = ListAuto();
            for (int i = 0; i < autos.Length; i++) if (autos[i] != null) return true;

            return SaveFormat.ReadHeader(SaveSystem.QuickSavePath) != null;
        }

        private SaveHeader[] ListManual()
        {
            if (_manualSlots == null)
            {
                _manualSlots = new SaveHeader[SaveSystem.ManualSlotCount];
                for (int i = 0; i < _manualSlots.Length; i++)
                    _manualSlots[i] = SaveFormat.ReadHeader(SaveSystem.SlotPath(i));
            }
            return _manualSlots;
        }

        private SaveHeader[] ListAuto()
        {
            if (_autoSlots == null)
            {
                _autoSlots = new SaveHeader[SaveSystem.AutosaveSlotCount];
                for (int i = 0; i < _autoSlots.Length; i++)
                    _autoSlots[i] = SaveFormat.ReadHeader(SaveSystem.AutosavePath(i));
            }
            return _autoSlots;
        }

        private void ShowNewCity()
        {
            SetHeading("NEW CITY");

            var entries = new List<MenuEntry>
            {
                new MenuEntry
                {
                    Label = "MAP SIZE",
                    Help = "BIGGER MAPS TAKE LONGER TO GENERATE",
                    Value = () => MapSizeNames[_mapSizeIndex] + " " + MapSizes[_mapSizeIndex],
                    Adjust = d => _mapSizeIndex = (int)Mathf.Repeat(_mapSizeIndex + d, MapSizes.Length)
                },
                new MenuEntry
                {
                    Label = "SEED",
                    Help = "THE SAME SEED ALWAYS MAKES THE SAME LAND",
                    Value = () => _request.Terrain.Seed.ToString(),
                    Adjust = d => _request.Terrain.Seed = Mathf.Max(1, _request.Terrain.Seed + d * 1771)
                },
                new MenuEntry
                {
                    Label = "RANDOM SEED",
                    Help = "ROLL A NEW ONE",
                    Activate = () =>
                    {
                        _request.Terrain.Seed = Random.Range(1, int.MaxValue);
                        _list.Refresh(true);
                        Announcer.Say("Seed " + _request.Terrain.Seed, AnnouncePriority.Normal);
                    }
                },
                new MenuEntry
                {
                    Label = "SEA",
                    Help = "WHICH EDGE THE OCEAN LIES ON",
                    Value = () => EdgeNames[_request.Terrain.OceanEdge & 3],
                    Adjust = d => _request.Terrain.OceanEdge = (int)Mathf.Repeat(_request.Terrain.OceanEdge + d, 4)
                },
                new MenuEntry
                {
                    Label = "RIVERS",
                    Help = "RIVERS MAKE THE BEST FARMLAND",
                    Value = () => _request.Terrain.RiverCount.ToString(),
                    Adjust = d => _request.Terrain.RiverCount = Mathf.Clamp(_request.Terrain.RiverCount + d, 0, 8)
                },
                new MenuEntry
                {
                    Label = "LAKES",
                    Help = "INLAND WATER IN THE HIGHLANDS",
                    Value = () => Percent(_request.Terrain.LakeAmount),
                    Adjust = d => _request.Terrain.LakeAmount = Mathf.Clamp01(_request.Terrain.LakeAmount + d * 0.1f)
                },
                new MenuEntry
                {
                    Label = "HILLS",
                    Help = "STEEP GROUND CANNOT BE BUILT ON",
                    Value = () => Percent(_request.Terrain.MountainAmount),
                    Adjust = d => _request.Terrain.MountainAmount = Mathf.Clamp01(_request.Terrain.MountainAmount + d * 0.1f)
                },
                new MenuEntry
                {
                    Label = "FOREST",
                    Help = "TREES SOAK UP POLLUTION",
                    Value = () => Percent(_request.Terrain.ForestAmount),
                    Adjust = d => _request.Terrain.ForestAmount = Mathf.Clamp01(_request.Terrain.ForestAmount + d * 0.1f)
                },
                new MenuEntry
                {
                    Label = "DIFFICULTY",
                    Help = "SETS YOUR PURSE AND HOW OFTEN THINGS GO WRONG",
                    Value = () => _difficulty.ToString().ToUpperInvariant(),
                    Adjust = d => _difficulty = (Difficulty)(int)Mathf.Repeat((int)_difficulty + d, 3)
                },
                new MenuEntry
                {
                    Label = "BEGIN",
                    Help = "GENERATE THE MAP AND START BUILDING",
                    Activate = BeginNewCity
                },
                new MenuEntry
                {
                    Label = "BACK",
                    Help = "RETURN TO THE MAIN MENU",
                    Activate = () => GoTo(Page.Main)
                }
            };

            _list.SetEntries(entries);
        }

        private static string Percent(float value01)
        {
            return Mathf.RoundToInt(Mathf.Clamp01(value01) * 100f) + "%";
        }

        private void BeginNewCity()
        {
            _request.Terrain.Width = MapSizes[_mapSizeIndex];
            _request.Terrain.Depth = MapSizes[_mapSizeIndex];

            switch (_difficulty)
            {
                case Difficulty.Relaxed:
                    _request.StartingFunds = 60000;
                    _request.DisasterFrequency = 0f;
                    break;
                case Difficulty.Demanding:
                    _request.StartingFunds = 12000;
                    _request.DisasterFrequency = 1.8f;
                    break;
                default:
                    _request.StartingFunds = 25000;
                    _request.DisasterFrequency = 1f;
                    break;
            }

            Announcer.Say("Generating a " + _request.Terrain.Width + " by " + _request.Terrain.Depth + " map.",
                AnnouncePriority.Assertive);

            if (StartRequested != null) StartRequested(_request);
        }

        private void ShowLoadCity()
        {
            SetHeading("LOAD CITY");

            // Re-read from disk each time the page opens, so a save made this session shows up.
            _manualSlots = null;
            _autoSlots = null;

            var entries = new List<MenuEntry>();

            SaveHeader quick = SaveFormat.ReadHeader(SaveSystem.QuickSavePath);
            if (quick != null) entries.Add(SaveEntry("QUICK SAVE", quick, SaveSystem.QuickSavePath));

            SaveHeader[] manual = ListManual();
            for (int i = 0; i < manual.Length; i++)
            {
                if (manual[i] == null) continue;
                entries.Add(SaveEntry("SLOT " + (i + 1), manual[i], SaveSystem.SlotPath(i)));
            }

            SaveHeader[] autos = ListAuto();
            for (int i = 0; i < autos.Length; i++)
            {
                if (autos[i] == null) continue;
                entries.Add(SaveEntry("AUTO " + (i + 1), autos[i], SaveSystem.AutosavePath(i)));
            }

            if (entries.Count == 0)
            {
                entries.Add(new MenuEntry
                {
                    Label = "NO SAVED CITIES",
                    Help = "SAVE FROM INSIDE THE GAME WITH F5 OR CONTROL S",
                    Enabled = () => false
                });
            }

            entries.Add(new MenuEntry
            {
                Label = "BACK",
                Help = "RETURN TO THE MAIN MENU",
                Activate = () => GoTo(Page.Main)
            });

            _list.SetEntries(entries);
        }

        private MenuEntry SaveEntry(string label, SaveHeader header, string path)
        {
            string city = (header.CityName ?? "CITY").ToUpperInvariant();

            return new MenuEntry
            {
                Label = label + "  " + city,
                Help = header.Population.ToString("n0").ToUpperInvariant() + " PEOPLE   LEVEL "
                       + header.Level + "   " + header.MapWidth + "X" + header.MapDepth
                       + "   " + header.DescribeTime().ToUpperInvariant(),
                Activate = () =>
                {
                    Announcer.Say("Loading " + header.CityName, AnnouncePriority.Assertive);
                    if (LoadRequested != null) LoadRequested(path);
                }
            };
        }

        private void ShowControls()
        {
            SetHeading("CONTROLS");

            string[,] rows =
            {
                { "MOVE", "W A S D OR ARROWS" },
                { "ZOOM", "MOUSE WHEEL" },
                { "ROTATE", "COMMA AND FULL STOP" },
                { "BUILD WHEEL", "HOLD Q" },
                { "DATA VIEWS", "HOLD TAB" },
                { "CROPS", "HOLD F" },
                { "PLACE", "LEFT MOUSE, DRAG TO LAY" },
                { "CANCEL", "RIGHT MOUSE" },
                { "SOW FIELD", "ENTER" },
                { "SPEED", "SPACE, 1, 2, 3" },
                { "SAVE", "F5 QUICK, CONTROL S SCREEN" },
                { "READ CITY ALOUD", "H" },
                { "OPTIONS", "ESCAPE" }
            };

            var entries = new List<MenuEntry>();
            for (int i = 0; i < rows.GetLength(0); i++)
            {
                string key = rows[i, 1];
                entries.Add(new MenuEntry
                {
                    Label = rows[i, 0],
                    Help = key,
                    Value = () => key,
                    Enabled = () => true
                });
            }

            entries.Add(new MenuEntry
            {
                Label = "BACK",
                Help = "RETURN TO THE MAIN MENU",
                Activate = () => GoTo(Page.Main)
            });

            _list.SetEntries(entries, entries.Count - 1);
        }

        private void ShowCredits()
        {
            SetHeading("CREDITS");

            var entries = new List<MenuEntry>
            {
                new MenuEntry { Label = "EVERY MESH", Help = "GENERATED IN CODE AT RUNTIME", Enabled = () => false },
                new MenuEntry { Label = "EVERY SOUND", Help = "SYNTHESISED FROM OSCILLATORS AND NOISE", Enabled = () => false },
                new MenuEntry { Label = "THIS TYPEFACE", Help = "A FIVE BY SEVEN BITMAP FONT, DRAWN BY HAND", Enabled = () => false },
                new MenuEntry { Label = "NO ART ASSETS", Help = "THERE IS NOT ONE IMAGE FILE IN THE PROJECT", Enabled = () => false },
                new MenuEntry
                {
                    Label = "BACK",
                    Help = "RETURN TO THE MAIN MENU",
                    Activate = () => GoTo(Page.Main)
                }
            };

            _list.SetEntries(entries, entries.Count - 1);
        }

        private void ShowConfirmQuit()
        {
            SetHeading("QUIT?");

            var entries = new List<MenuEntry>
            {
                new MenuEntry
                {
                    Label = "NO, GO BACK",
                    Help = "RETURN TO THE MAIN MENU",
                    Activate = () => GoTo(Page.Main)
                },
                new MenuEntry
                {
                    Label = "YES, QUIT",
                    Help = "ANYTHING UNSAVED WILL BE LOST",
                    Activate = () => { if (QuitRequested != null) QuitRequested(); }
                }
            };

            _list.SetEntries(entries);
        }

        // ---- Input -------------------------------------------------------------------

        private void Update()
        {
            UpdateBackdropAspect();

            if (_page == Page.Attract)
            {
                UpdateAttract();
                return;
            }

            if (Input.GetKeyDown(KeyCode.UpArrow) || Input.GetKeyDown(KeyCode.W)) _list.Move(-1);
            if (Input.GetKeyDown(KeyCode.DownArrow) || Input.GetKeyDown(KeyCode.S)) _list.Move(1);
            if (Input.GetKeyDown(KeyCode.LeftArrow) || Input.GetKeyDown(KeyCode.A)) _list.Adjust(-1);
            if (Input.GetKeyDown(KeyCode.RightArrow) || Input.GetKeyDown(KeyCode.D)) _list.Adjust(1);

            if (Input.GetKeyDown(KeyCode.Return) || Input.GetKeyDown(KeyCode.KeypadEnter) || Input.GetKeyDown(KeyCode.Space))
                _list.Activate();

            if (Input.GetKeyDown(KeyCode.Escape)) Back();
        }

        private int _lastWidth, _lastHeight;

        /// <summary>
        /// Keeps the backdrop shader's aspect in step with the window. The sun is drawn from a
        /// distance in UV space, so without this it stretches into an ellipse on a wide display
        /// and squashes when the window is resized.
        /// </summary>
        private void UpdateBackdropAspect()
        {
            if (Screen.width == _lastWidth && Screen.height == _lastHeight) return;

            _lastWidth = Screen.width;
            _lastHeight = Screen.height;

            Material material = RetroTheme.BackdropMaterial;
            if (material == null || _lastHeight <= 0) return;

            material.SetFloat("_Aspect", _lastWidth / (float)_lastHeight);
        }

        private void UpdateAttract()
        {
            // Blink the prompt, unless the player has asked for no motion.
            if (!AccessibilitySettings.Instance.ReduceMotion)
            {
                _blinkTimer += Time.unscaledDeltaTime;
                if (_blinkTimer >= 0.55f)
                {
                    _blinkTimer = 0f;
                    _blinkOn = !_blinkOn;
                    _pressStart.enabled = _blinkOn;
                }
            }
            else
            {
                _pressStart.enabled = true;
            }

            if (Input.anyKeyDown)
            {
                _pressStart.enabled = true;
                if (Audio != null) Audio.PlayUi(SoundId.PowerOn);
                GoTo(Page.Main);
            }
        }

        private void Back()
        {
            if (Audio != null) Audio.PlayUi(SoundId.MenuBack);

            switch (_page)
            {
                case Page.Main:
                    if (GameInProgress) Dismiss();
                    break;
                default:
                    GoTo(Page.Main);
                    break;
            }
        }

        // ---- Visibility -------------------------------------------------------------------

        public void Show(bool gameInProgress)
        {
            GameInProgress = gameInProgress;
            _root.gameObject.SetActive(true);

            if (_music != null && !_music.isPlaying) _music.Play();

            _manualSlots = null;
            _autoSlots = null;

            GoTo(gameInProgress ? Page.Main : Page.Attract);
        }

        /// <summary>Hides the menu and hands control back to the city.</summary>
        public void Dismiss()
        {
            _root.gameObject.SetActive(false);
            if (_music != null) _music.Stop();
            Announcer.Say("Back to the city", AnnouncePriority.Polite);
        }

        public bool IsVisible
        {
            get { return _root != null && _root.gameObject.activeSelf; }
        }

        /// <summary>Fades the theme out, for when a city starts.</summary>
        public void StopMusic()
        {
            if (_music != null) _music.Stop();
        }
    }
}
