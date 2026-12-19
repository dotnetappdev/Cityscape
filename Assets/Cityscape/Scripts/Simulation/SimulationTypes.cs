using UnityEngine;

namespace Cityscape.Simulation
{
    /// <summary>
    /// A rolling history of a single statistic, for the graphs in the statistics panel.
    /// Fixed-size ring buffer so a long game does not grow memory without bound.
    /// </summary>
    public sealed class StatHistory
    {
        private readonly float[] _values;
        private int _head;
        private int _count;

        public string Label { get; private set; }
        public int Capacity { get { return _values.Length; } }
        public int Count { get { return _count; } }

        public StatHistory(string label, int capacity = 180)
        {
            Label = label;
            _values = new float[Mathf.Max(8, capacity)];
        }

        public void Push(float value)
        {
            _values[_head] = value;
            _head = (_head + 1) % _values.Length;
            if (_count < _values.Length) _count++;
        }

        /// <summary>Index 0 is the oldest retained sample.</summary>
        public float this[int index]
        {
            get
            {
                if (_count == 0) return 0f;
                int start = (_head - _count + _values.Length) % _values.Length;
                return _values[(start + Mathf.Clamp(index, 0, _count - 1)) % _values.Length];
            }
        }

        public float Latest { get { return _count == 0 ? 0f : this[_count - 1]; } }

        public float Max
        {
            get
            {
                float m = 0f;
                for (int i = 0; i < _count; i++) m = Mathf.Max(m, this[i]);
                return m;
            }
        }

        public float Min
        {
            get
            {
                if (_count == 0) return 0f;
                float m = float.MaxValue;
                for (int i = 0; i < _count; i++) m = Mathf.Min(m, this[i]);
                return m;
            }
        }

        /// <summary>Change over the last n samples, for the little up/down arrows in the HUD.</summary>
        public float Trend(int window = 10)
        {
            if (_count < 2) return 0f;
            int w = Mathf.Min(window, _count - 1);
            return this[_count - 1] - this[_count - 1 - w];
        }
    }

    /// <summary>Severity of a notification, which decides its colour and whether it pauses the game.</summary>
    public enum AlertLevel
    {
        Info = 0,
        Good = 1,
        Warning = 2,
        Critical = 3
    }

    /// <summary>One entry in the notification feed.</summary>
    public struct CityAlert
    {
        public string Title;
        public string Detail;
        public AlertLevel Level;
        public float GameTime;
        public Util.Coord Location;
        public bool HasLocation;
    }
}
