using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Audio
{
    /// <summary>
    /// Every sound in the game, synthesised at startup. There are no audio files in this
    /// project: UI clicks, rain, wind, thunder, sirens and the level-up fanfare are all built
    /// out of oscillators and filtered noise into <see cref="AudioClip"/>s.
    ///
    /// That keeps the repository small and means the whole soundscape can be tuned by editing
    /// numbers here, the same way the palette tunes the visuals.
    /// </summary>
    public static class ProceduralAudio
    {
        public const int SampleRate = 44100;

        private static readonly Dictionary<string, AudioClip> _cache = new Dictionary<string, AudioClip>();

        public static AudioClip Get(string id)
        {
            AudioClip clip;
            if (_cache.TryGetValue(id, out clip) && clip != null) return clip;

            clip = Synthesise(id);
            _cache[id] = clip;
            return clip;
        }

        private static AudioClip Synthesise(string id)
        {
            switch (id)
            {
                case SoundId.UiHover: return Blip("ui_hover", 1180f, 0.045f, 0.1f, 0.4f);
                case SoundId.UiClick: return Blip("ui_click", 820f, 0.07f, 0.22f, 0.55f);
                case SoundId.UiConfirm: return Arpeggio("ui_confirm", new[] { 660f, 880f, 1320f }, 0.07f, 0.28f);
                case SoundId.UiCancel: return Blip("ui_cancel", 340f, 0.11f, 0.22f, 0.5f);
                case SoundId.UiError: return Buzz("ui_error", 160f, 0.2f, 0.3f);
                case SoundId.RadialOpen: return Sweep("radial_open", 420f, 1150f, 0.18f, 0.22f);
                case SoundId.RadialClose: return Sweep("radial_close", 1150f, 420f, 0.14f, 0.2f);
                case SoundId.RadialTick: return Blip("radial_tick", 1480f, 0.03f, 0.14f, 0.3f);

                case SoundId.PlaceBuilding: return Thunk("place_building", 0.34f);
                case SoundId.PlaceRoad: return Gravel("place_road", 0.22f);
                case SoundId.Demolish: return Crunch("demolish", 0.55f);
                case SoundId.Sow: return Rustle("sow", 0.3f);
                case SoundId.Harvest: return Arpeggio("harvest", new[] { 523f, 659f, 784f, 1046f }, 0.08f, 0.3f);
                case SoundId.Cash: return Arpeggio("cash", new[] { 988f, 1319f }, 0.06f, 0.26f);
                case SoundId.LevelUp: return Fanfare("level_up");
                case SoundId.Milestone: return Arpeggio("milestone", new[] { 523f, 784f, 1046f, 1568f }, 0.1f, 0.34f);
                case SoundId.Warning: return TwoTone("warning", 740f, 560f, 0.16f, 2, 0.32f);
                case SoundId.Siren: return Siren("siren", 1.6f);

                case SoundId.MenuMove: return Blip("menu_move", 980f, 0.04f, 0.5f, 0.42f);
                case SoundId.MenuSelect: return Arpeggio("menu_select", new[] { 784f, 1046f, 1568f }, 0.055f, 0.3f);
                case SoundId.MenuBack: return Sweep("menu_back", 760f, 300f, 0.13f, 0.3f);
                case SoundId.MenuDenied: return Buzz("menu_denied", 120f, 0.22f, 0.3f);
                case SoundId.PowerOn: return PowerOnChime("power_on");
                case SoundId.MenuTheme: return MenuTheme("menu_theme");

                case SoundId.AmbientWind: return WindLoop("wind", 4f);
                case SoundId.AmbientRain: return RainLoop("rain", 3f);
                case SoundId.AmbientTraffic: return TrafficLoop("traffic", 3f);
                case SoundId.AmbientCountryside: return BirdLoop("countryside", 6f);
                case SoundId.AmbientWaves: return WaveLoop("waves", 5f);
                case SoundId.Thunder: return Thunder("thunder", 2.6f);

                default: return Blip("fallback", 600f, 0.08f, 0.2f, 0.4f);
            }
        }

        // ---- Helpers -----------------------------------------------------------------

        private static AudioClip Make(string name, float[] samples, bool loop = false)
        {
            var clip = AudioClip.Create(name, samples.Length, 1, SampleRate, false);
            clip.SetData(samples, 0);
            return clip;
        }

        private static float[] Buffer(float seconds)
        {
            return new float[Mathf.Max(1, Mathf.RoundToInt(seconds * SampleRate))];
        }

        /// <summary>Attack-decay envelope, which is what keeps synthesised blips from clicking.</summary>
        private static float Envelope(float t, float duration, float attack = 0.004f)
        {
            if (t < attack) return t / attack;
            float decay = (t - attack) / Mathf.Max(0.0001f, duration - attack);
            return Mathf.Exp(-decay * 4.2f);
        }

        private static float SoftClip(float x)
        {
            return x / (1f + Mathf.Abs(x));
        }

        // ---- UI -------------------------------------------------------------------------

        /// <summary>A short sine blip with a touch of second harmonic. The workhorse UI sound.</summary>
        private static AudioClip Blip(string name, float frequency, float duration, float harmonic, float gain)
        {
            float[] data = Buffer(duration);
            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float phase = 2f * Mathf.PI * frequency * t;
                float v = Mathf.Sin(phase) + Mathf.Sin(phase * 2f) * harmonic;
                data[i] = v * Envelope(t, duration) * gain;
            }
            return Make(name, data);
        }

        private static AudioClip Buzz(string name, float frequency, float duration, float gain)
        {
            float[] data = Buffer(duration);
            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                // Square-ish wave for an unmistakably negative tone.
                float v = Mathf.Sign(Mathf.Sin(2f * Mathf.PI * frequency * t)) * 0.6f
                        + Mathf.Sin(2f * Mathf.PI * frequency * 1.5f * t) * 0.3f;
                data[i] = SoftClip(v) * Envelope(t, duration, 0.01f) * gain;
            }
            return Make(name, data);
        }

        private static AudioClip Sweep(string name, float from, float to, float duration, float gain)
        {
            float[] data = Buffer(duration);
            float phase = 0f;
            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float progress = t / duration;
                float frequency = Mathf.Lerp(from, to, Easing.OutCubic(progress));
                phase += 2f * Mathf.PI * frequency / SampleRate;
                data[i] = Mathf.Sin(phase) * Envelope(t, duration, 0.008f) * gain;
            }
            return Make(name, data);
        }

        private static AudioClip Arpeggio(string name, float[] notes, float noteDuration, float gain)
        {
            float total = notes.Length * noteDuration + 0.2f;
            float[] data = Buffer(total);

            for (int n = 0; n < notes.Length; n++)
            {
                int start = Mathf.RoundToInt(n * noteDuration * SampleRate);
                float noteLength = noteDuration + 0.18f;
                int length = Mathf.RoundToInt(noteLength * SampleRate);

                for (int i = 0; i < length; i++)
                {
                    int index = start + i;
                    if (index >= data.Length) break;

                    float t = i / (float)SampleRate;
                    float phase = 2f * Mathf.PI * notes[n] * t;
                    float v = Mathf.Sin(phase) * 0.7f + Mathf.Sin(phase * 2f) * 0.2f + Mathf.Sin(phase * 3f) * 0.08f;
                    data[index] += v * Envelope(t, noteLength) * gain;
                }
            }

            for (int i = 0; i < data.Length; i++) data[i] = SoftClip(data[i]);
            return Make(name, data);
        }

        private static AudioClip Fanfare(string name)
        {
            // A rising major triad with a held fifth on top - unmistakably a reward.
            float[] notes = { 523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f };
            float[] data = Buffer(1.5f);

            for (int n = 0; n < notes.Length; n++)
            {
                float startTime = n * 0.11f;
                float noteLength = n == notes.Length - 1 ? 0.9f : 0.42f;
                int start = Mathf.RoundToInt(startTime * SampleRate);
                int length = Mathf.RoundToInt(noteLength * SampleRate);

                for (int i = 0; i < length; i++)
                {
                    int index = start + i;
                    if (index >= data.Length) break;

                    float t = i / (float)SampleRate;
                    float phase = 2f * Mathf.PI * notes[n] * t;
                    // A little vibrato on the long final note.
                    if (n == notes.Length - 1) phase += Mathf.Sin(2f * Mathf.PI * 5.5f * t) * 0.12f;

                    float v = Mathf.Sin(phase) * 0.6f + Mathf.Sin(phase * 2f) * 0.22f + Mathf.Sin(phase * 4f) * 0.06f;
                    data[index] += v * Envelope(t, noteLength, 0.012f) * 0.34f;
                }
            }

            for (int i = 0; i < data.Length; i++) data[i] = SoftClip(data[i]);
            return Make(name, data);
        }

        private static AudioClip TwoTone(string name, float high, float low, float noteDuration, int repeats, float gain)
        {
            float total = repeats * noteDuration * 2f;
            float[] data = Buffer(total);

            for (int r = 0; r < repeats * 2; r++)
            {
                float frequency = r % 2 == 0 ? high : low;
                int start = Mathf.RoundToInt(r * noteDuration * SampleRate);
                int length = Mathf.RoundToInt(noteDuration * SampleRate);

                for (int i = 0; i < length; i++)
                {
                    int index = start + i;
                    if (index >= data.Length) break;
                    float t = i / (float)SampleRate;
                    data[index] = Mathf.Sin(2f * Mathf.PI * frequency * t) * Envelope(t, noteDuration, 0.01f) * gain;
                }
            }
            return Make(name, data);
        }

        /// <summary>Emergency siren: a continuous tone swept between two pitches.</summary>
        private static AudioClip Siren(string name, float duration)
        {
            float[] data = Buffer(duration);
            float phase = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                // Two-second wail cycle.
                float sweep = Mathf.Sin(2f * Mathf.PI * 0.9f * t) * 0.5f + 0.5f;
                float frequency = Mathf.Lerp(620f, 1080f, sweep);
                phase += 2f * Mathf.PI * frequency / SampleRate;

                float v = Mathf.Sin(phase) * 0.65f + Mathf.Sin(phase * 2f) * 0.18f;
                // Gentle fade at both ends so it loops without a click.
                float fade = Mathf.Min(1f, Mathf.Min(t, duration - t) / 0.05f);
                data[i] = v * fade * 0.4f;
            }
            return Make(name, data, true);
        }

        // ---- Construction -------------------------------------------------------------------

        /// <summary>A low wooden thud with a hint of pitch - something being set down.</summary>
        private static AudioClip Thunk(string name, float duration)
        {
            float[] data = Buffer(duration);
            float noise = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                // Pitch drops quickly, which reads as mass.
                float frequency = Mathf.Lerp(190f, 70f, Mathf.Clamp01(t / 0.12f));
                float body = Mathf.Sin(2f * Mathf.PI * frequency * t);

                noise = noise * 0.86f + (Random.value * 2f - 1f) * 0.14f;

                data[i] = (body * 0.7f + noise * 0.5f) * Envelope(t, duration, 0.002f) * 0.55f;
            }
            return Make(name, data);
        }

        /// <summary>Gravel being spread - filtered noise bursts.</summary>
        private static AudioClip Gravel(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;
                lp = Mathf.Lerp(lp, raw, 0.38f);

                // Grain: amplitude modulation at an audio-rate-adjacent frequency.
                float grain = 0.6f + 0.4f * Mathf.Sin(2f * Mathf.PI * 47f * t);
                data[i] = lp * grain * Envelope(t, duration, 0.01f) * 0.42f;
            }
            return Make(name, data);
        }

        /// <summary>Masonry collapsing: a noise burst with a long, uneven tail.</summary>
        private static AudioClip Crunch(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp = 0f;
            float bp = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;

                lp = Mathf.Lerp(lp, raw, 0.22f);
                bp = Mathf.Lerp(bp, raw - lp, 0.5f);

                // Debris: random extra hits scattered through the tail.
                float debris = Random.value < 0.004f ? (Random.value * 2f - 1f) * 0.8f : 0f;

                float rumble = Mathf.Sin(2f * Mathf.PI * 52f * t) * Mathf.Exp(-t * 9f) * 0.5f;
                data[i] = SoftClip((lp * 0.8f + bp * 0.4f + debris + rumble) * Envelope(t, duration, 0.003f)) * 0.5f;
            }
            return Make(name, data);
        }

        /// <summary>Seed being broadcast across soil.</summary>
        private static AudioClip Rustle(string name, float duration)
        {
            float[] data = Buffer(duration);
            float hp = 0f;
            float prev = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;
                hp = raw - prev + hp * 0.82f;   // simple high pass for a dry, papery texture
                prev = raw;

                float shake = 0.5f + 0.5f * Mathf.Sin(2f * Mathf.PI * 11f * t);
                data[i] = hp * shake * Envelope(t, duration, 0.02f) * 0.3f;
            }
            return Make(name, data);
        }

        // ---- Chiptune -------------------------------------------------------------------
        // A tiny three-channel tracker, in the spirit of the sound chips of the period: one
        // pulse-wave lead, one pulse bass running arpeggios, and a noise channel for percussion.

        /// <summary>Equal temperament from A4 = 440. Note 0 is C0.</summary>
        private static float NoteHz(int semitoneFromC0)
        {
            return 16.3516f * Mathf.Pow(2f, semitoneFromC0 / 12f);
        }

        /// <summary>Pulse wave with variable duty. Duty is what distinguishes the era's voices.</summary>
        private static float Pulse(float phase, float duty)
        {
            return (phase % 1f) < duty ? 1f : -1f;
        }

        private static float Triangle(float phase)
        {
            float t = phase % 1f;
            return 4f * Mathf.Abs(t - 0.5f) - 1f;
        }

        /// <summary>
        /// The menu theme: eight bars over a minor progression, looping seamlessly.
        ///
        /// The progression is vi-IV-I-V in A minor, which is the backbone of more 1980s game
        /// and film music than any other four chords, and is exactly why it sounds like a title
        /// screen the moment it starts.
        /// </summary>
        private static AudioClip MenuTheme(string name)
        {
            const float bpm = 112f;
            const float beat = 60f / bpm;
            const int bars = 8;
            float barLength = beat * 4f;
            float duration = bars * barLength;

            float[] data = Buffer(duration);

            // Roots: A2, F2, C3, G2 - each held for two bars.
            int[] roots = { 33, 29, 36, 31 };
            // Triad shapes over each root, as semitone offsets.
            int[][] chords =
            {
                new[] { 0, 3, 7 },    // minor
                new[] { 0, 4, 7 },    // major
                new[] { 0, 4, 7 },
                new[] { 0, 4, 7 }
            };

            // Lead line, in scale degrees of A natural minor, with -1 for a rest.
            float sixteenth = beat * 0.25f;
            int sixteenthsPerBar = 16;

            int[] lead =
            {
                12, -1, 10, 12, 15, -1, 14, 12,
                10, -1, 8, 10, 12, -1, 10, 8,
                7, -1, 8, 10, 12, -1, 15, 17,
                15, -1, 12, 10, 12, -1, -1, -1,
                12, -1, 10, 12, 15, -1, 19, 17,
                15, -1, 14, 12, 10, -1, 12, 14,
                15, -1, 17, 19, 20, -1, 19, 17,
                15, -1, 12, 10, 12, -1, -1, -1
            };

            // ---- Lead: a bright, narrow pulse with a little vibrato ---------------------
            // The phrase is four bars long and the progression is eight, so it plays twice -
            // the second time over the other half of the chords, which is the cheapest way to
            // make eight bars sound composed rather than looped.
            int totalSteps = bars * sixteenthsPerBar;

            for (int step = 0; step < totalSteps; step++)
            {
                int degree = lead[step % lead.Length];
                if (degree < 0) continue;

                int bar = step / sixteenthsPerBar;
                int chordIndex = (bar / 2) % roots.Length;
                int root = roots[chordIndex];

                float frequency = NoteHz(root + 24 + degree);
                float startTime = step * sixteenth;
                float noteLength = sixteenth * 1.9f;

                RenderPulseNote(data, startTime, noteLength, frequency, 0.25f, 0.16f, true);
            }

            // ---- Bass: an arpeggio through the chord, straight sixteenths -----------------
            for (int bar = 0; bar < bars; bar++)
            {
                int chordIndex = (bar / 2) % roots.Length;
                int root = roots[chordIndex];
                int[] shape = chords[chordIndex];

                for (int step = 0; step < sixteenthsPerBar; step++)
                {
                    int degree = shape[step % shape.Length];
                    int octave = (step % 8) < 4 ? 0 : 12;

                    float frequency = NoteHz(root + degree + octave);
                    float startTime = (bar * sixteenthsPerBar + step) * sixteenth;

                    RenderPulseNote(data, startTime, sixteenth * 0.9f, frequency, 0.5f, 0.11f, false);
                }
            }

            // ---- Pad: a quiet triangle holding the root, which glues the arpeggio together ----
            for (int bar = 0; bar < bars; bar++)
            {
                int chordIndex = (bar / 2) % roots.Length;
                float frequency = NoteHz(roots[chordIndex] - 12);
                RenderTriangleNote(data, bar * barLength, barLength, frequency, 0.08f);
            }

            // ---- Percussion: noise hats on the offbeat, a thump on one and three -------------
            for (int bar = 0; bar < bars; bar++)
            {
                for (int step = 0; step < sixteenthsPerBar; step++)
                {
                    float startTime = (bar * sixteenthsPerBar + step) * sixteenth;

                    if (step % 4 == 2) RenderNoiseHit(data, startTime, 0.045f, 0.055f, 0.5f);
                    if (step == 0 || step == 8) RenderThump(data, startTime, 0.13f, 0.3f);
                }
            }

            for (int i = 0; i < data.Length; i++) data[i] = SoftClip(data[i]);

            CrossfadeLoop(data, 0.04f);
            return Make(name, data, true);
        }

        private static void RenderPulseNote(float[] data, float startTime, float length, float frequency,
                                            float duty, float gain, bool vibrato)
        {
            int start = Mathf.RoundToInt(startTime * SampleRate);
            int count = Mathf.RoundToInt(length * SampleRate);
            float phase = 0f;

            for (int i = 0; i < count; i++)
            {
                int index = start + i;
                if (index < 0 || index >= data.Length) break;

                float t = i / (float)SampleRate;
                float f = frequency;
                if (vibrato) f *= 1f + Mathf.Sin(2f * Mathf.PI * 5.5f * t) * 0.006f;

                phase += f / SampleRate;

                // Percussive envelope: instant attack, quick decay, which is how a pulse channel
                // with no filter actually behaves.
                float envelope = Envelope(t, length, 0.002f);
                data[index] += Pulse(phase, duty) * envelope * gain;
            }
        }

        private static void RenderTriangleNote(float[] data, float startTime, float length, float frequency, float gain)
        {
            int start = Mathf.RoundToInt(startTime * SampleRate);
            int count = Mathf.RoundToInt(length * SampleRate);
            float phase = 0f;

            for (int i = 0; i < count; i++)
            {
                int index = start + i;
                if (index < 0 || index >= data.Length) break;

                float t = i / (float)SampleRate;
                phase += frequency / SampleRate;

                // Slow swell rather than a pluck, so it sits underneath everything.
                float envelope = Mathf.Min(1f, t / 0.25f) * Mathf.Min(1f, (length - t) / 0.3f);
                data[index] += Triangle(phase) * Mathf.Max(0f, envelope) * gain;
            }
        }

        private static void RenderNoiseHit(float[] data, float startTime, float length, float gain, float decay)
        {
            int start = Mathf.RoundToInt(startTime * SampleRate);
            int count = Mathf.RoundToInt(length * SampleRate);
            float previous = 0f;

            for (int i = 0; i < count; i++)
            {
                int index = start + i;
                if (index < 0 || index >= data.Length) break;

                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;

                // High-passed, so it reads as a hat rather than a wash.
                float hp = raw - previous;
                previous = raw;

                data[index] += hp * Mathf.Exp(-t / Mathf.Max(0.001f, decay * length)) * gain;
            }
        }

        private static void RenderThump(float[] data, float startTime, float length, float gain)
        {
            int start = Mathf.RoundToInt(startTime * SampleRate);
            int count = Mathf.RoundToInt(length * SampleRate);

            for (int i = 0; i < count; i++)
            {
                int index = start + i;
                if (index < 0 || index >= data.Length) break;

                float t = i / (float)SampleRate;
                // Pitch sweeping down fast is the whole trick to a chip kick drum.
                float frequency = Mathf.Lerp(150f, 48f, Mathf.Clamp01(t / 0.06f));
                data[index] += Mathf.Sin(2f * Mathf.PI * frequency * t) * Mathf.Exp(-t * 26f) * gain;
            }
        }

        /// <summary>The rising chime a machine of the era made when it finished its self-test.</summary>
        private static AudioClip PowerOnChime(string name)
        {
            float[] notes = { 392f, 523.25f, 659.25f, 1046.5f };
            float[] data = Buffer(1.1f);

            for (int n = 0; n < notes.Length; n++)
            {
                float start = n * 0.075f;
                float length = n == notes.Length - 1 ? 0.75f : 0.3f;
                RenderPulseNote(data, start, length, notes[n], 0.5f, 0.3f, n == notes.Length - 1);
            }

            for (int i = 0; i < data.Length; i++) data[i] = SoftClip(data[i]);
            return Make(name, data);
        }

        // ---- Ambience (all looping) ------------------------------------------------------------

        /// <summary>Wind: low-passed noise with slow gusting.</summary>
        private static AudioClip WindLoop(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp1 = 0f, lp2 = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;

                // Two poles of low pass gives the hollow, airy quality.
                lp1 = Mathf.Lerp(lp1, raw, 0.035f);
                lp2 = Mathf.Lerp(lp2, lp1, 0.035f);

                float gust = 0.55f + 0.45f * Mathf.Sin(2f * Mathf.PI * 0.11f * t)
                                  * Mathf.Sin(2f * Mathf.PI * 0.037f * t + 1.3f);

                data[i] = lp2 * gust * 2.6f;
            }

            CrossfadeLoop(data, 0.25f);
            return Make(name, data, true);
        }

        /// <summary>Rain: broadband hiss plus scattered heavier drops.</summary>
        private static AudioClip RainLoop(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float raw = Random.value * 2f - 1f;
                lp = Mathf.Lerp(lp, raw, 0.45f);

                float drop = 0f;
                if (Random.value < 0.0022f)
                    drop = (Random.value * 2f - 1f) * 0.55f;

                data[i] = (lp * 0.55f + drop) * 0.5f;
            }

            CrossfadeLoop(data, 0.2f);
            return Make(name, data, true);
        }

        /// <summary>Distant traffic: a low rumble with passing-vehicle swells.</summary>
        private static AudioClip TrafficLoop(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp1 = 0f, lp2 = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;
                lp1 = Mathf.Lerp(lp1, raw, 0.02f);
                lp2 = Mathf.Lerp(lp2, lp1, 0.05f);

                // A couple of vehicles sweeping past at different rates.
                float passA = Mathf.Exp(-Mathf.Pow(Mathf.Repeat(t, 2.3f) - 1.1f, 2f) * 7f);
                float passB = Mathf.Exp(-Mathf.Pow(Mathf.Repeat(t + 0.9f, 3.7f) - 1.8f, 2f) * 5f);

                float hum = Mathf.Sin(2f * Mathf.PI * 58f * t) * 0.12f
                          + Mathf.Sin(2f * Mathf.PI * 92f * t) * 0.07f;

                data[i] = (lp2 * 2.2f + hum) * (0.45f + passA * 0.5f + passB * 0.35f) * 0.6f;
            }

            CrossfadeLoop(data, 0.2f);
            return Make(name, data, true);
        }

        /// <summary>Countryside: birdsong over a faint breeze.</summary>
        private static AudioClip BirdLoop(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp = 0f;

            // Bed of air.
            for (int i = 0; i < data.Length; i++)
            {
                float raw = Random.value * 2f - 1f;
                lp = Mathf.Lerp(lp, raw, 0.01f);
                data[i] = lp * 1.4f;
            }

            // Scatter chirps: short frequency-swept sines at random intervals.
            var rng = new Rng(4242);
            float time = 0.3f;
            while (time < duration - 0.5f)
            {
                int start = Mathf.RoundToInt(time * SampleRate);
                int notes = rng.Range(2, 5);

                for (int n = 0; n < notes; n++)
                {
                    float noteStart = n * rng.Range(0.05f, 0.11f);
                    float noteLength = rng.Range(0.035f, 0.08f);
                    float f0 = rng.Range(2200f, 3800f);
                    float f1 = f0 * rng.Range(0.7f, 1.45f);

                    int noteOffset = start + Mathf.RoundToInt(noteStart * SampleRate);
                    int length = Mathf.RoundToInt(noteLength * SampleRate);
                    float phase = 0f;

                    for (int i = 0; i < length; i++)
                    {
                        int index = noteOffset + i;
                        if (index >= data.Length) break;

                        float t = i / (float)SampleRate;
                        float frequency = Mathf.Lerp(f0, f1, t / noteLength);
                        phase += 2f * Mathf.PI * frequency / SampleRate;
                        data[index] += Mathf.Sin(phase) * Envelope(t, noteLength, 0.006f) * 0.16f;
                    }
                }

                time += rng.Range(0.7f, 2.4f);
            }

            for (int i = 0; i < data.Length; i++) data[i] = SoftClip(data[i]);
            CrossfadeLoop(data, 0.25f);
            return Make(name, data, true);
        }

        /// <summary>Surf: slow swells of filtered noise.</summary>
        private static AudioClip WaveLoop(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;
                lp = Mathf.Lerp(lp, raw, 0.08f);

                // Two overlapping swell cycles so it never sounds metronomic.
                float swellA = Mathf.Pow(Mathf.Max(0f, Mathf.Sin(2f * Mathf.PI * t / 4.1f)), 2.2f);
                float swellB = Mathf.Pow(Mathf.Max(0f, Mathf.Sin(2f * Mathf.PI * t / 6.7f + 1.1f)), 2.6f);

                data[i] = lp * (0.2f + swellA * 0.8f + swellB * 0.5f) * 1.3f;
            }

            CrossfadeLoop(data, 0.4f);
            return Make(name, data, true);
        }

        /// <summary>Thunder: a crack followed by a long, rolling rumble.</summary>
        private static AudioClip Thunder(string name, float duration)
        {
            float[] data = Buffer(duration);
            float lp1 = 0f, lp2 = 0f, lp3 = 0f;

            for (int i = 0; i < data.Length; i++)
            {
                float t = i / (float)SampleRate;
                float raw = Random.value * 2f - 1f;

                // Heavy low passing for the body of the rumble.
                lp1 = Mathf.Lerp(lp1, raw, 0.05f);
                lp2 = Mathf.Lerp(lp2, lp1, 0.05f);
                lp3 = Mathf.Lerp(lp3, lp2, 0.08f);

                // The initial crack: a brief burst of brighter noise.
                float crack = t < 0.18f ? raw * Mathf.Exp(-t * 26f) * 0.55f : 0f;

                // Rolling: the rumble swells and fades a few times as it echoes.
                float roll = Mathf.Exp(-t * 1.1f)
                           * (0.6f + 0.4f * Mathf.Sin(2f * Mathf.PI * 1.7f * t)
                                    * Mathf.Sin(2f * Mathf.PI * 0.6f * t + 0.8f));

                data[i] = SoftClip((lp3 * 7f * roll) + crack) * 0.62f;
            }
            return Make(name, data);
        }

        /// <summary>
        /// Blends the tail of a buffer into its head so a looping clip has no seam. Without this
        /// every ambience loop ticks audibly once a cycle.
        /// </summary>
        private static void CrossfadeLoop(float[] data, float fadeSeconds)
        {
            int fade = Mathf.Min(Mathf.RoundToInt(fadeSeconds * SampleRate), data.Length / 3);
            if (fade <= 1) return;

            for (int i = 0; i < fade; i++)
            {
                float t = i / (float)fade;
                int tailIndex = data.Length - fade + i;
                data[i] = Mathf.Lerp(data[tailIndex], data[i], t);
            }

            // Trim what we just folded in so it is not heard twice.
            for (int i = data.Length - fade; i < data.Length; i++)
            {
                float t = (i - (data.Length - fade)) / (float)fade;
                data[i] *= 1f - t;
            }
        }
    }

    /// <summary>Stable identifiers for every sound, so nothing is addressed by a loose string.</summary>
    public static class SoundId
    {
        public const string UiHover = "ui_hover";
        public const string UiClick = "ui_click";
        public const string UiConfirm = "ui_confirm";
        public const string UiCancel = "ui_cancel";
        public const string UiError = "ui_error";
        public const string RadialOpen = "radial_open";
        public const string RadialClose = "radial_close";
        public const string RadialTick = "radial_tick";

        public const string PlaceBuilding = "place_building";
        public const string PlaceRoad = "place_road";
        public const string Demolish = "demolish";
        public const string Sow = "sow";
        public const string Harvest = "harvest";
        public const string Cash = "cash";
        public const string LevelUp = "level_up";
        public const string Milestone = "milestone";
        public const string Warning = "warning";
        public const string Siren = "siren";

        public const string MenuMove = "menu_move";
        public const string MenuSelect = "menu_select";
        public const string MenuBack = "menu_back";
        public const string MenuDenied = "menu_denied";
        public const string MenuTheme = "menu_theme";
        public const string PowerOn = "power_on";

        public const string AmbientWind = "ambient_wind";
        public const string AmbientRain = "ambient_rain";
        public const string AmbientTraffic = "ambient_traffic";
        public const string AmbientCountryside = "ambient_countryside";
        public const string AmbientWaves = "ambient_waves";
        public const string Thunder = "thunder";
    }
}
