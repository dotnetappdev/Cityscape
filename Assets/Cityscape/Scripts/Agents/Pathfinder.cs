using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Agents
{
    /// <summary>
    /// A* over the road grid, shared by every agent. One instance, reused: the open set and
    /// score arrays are allocated once and cleared with a generation counter, so finding a path
    /// for the two-hundredth car of the frame allocates nothing.
    /// </summary>
    public sealed class Pathfinder
    {
        private readonly WorldGrid _grid;
        private readonly RoadNetwork _roads;

        private readonly float[] _gScore;
        private readonly float[] _fScore;
        private readonly int[] _cameFrom;
        private readonly int[] _generation;
        private readonly bool[] _closed;
        private readonly bool[] _inOpen;
        private int _currentGeneration;

        private readonly List<int> _open = new List<int>(512);

        /// <summary>Caps the work a single query may do, so one impossible request cannot stall a frame.</summary>
        public int MaxExpansions = 4000;

        public Pathfinder(WorldGrid grid, RoadNetwork roads)
        {
            _grid = grid;
            _roads = roads;
            int n = grid.Width * grid.Depth;
            _gScore = new float[n];
            _fScore = new float[n];
            _cameFrom = new int[n];
            _generation = new int[n];
            _closed = new bool[n];
            _inOpen = new bool[n];
        }

        /// <summary>
        /// Finds a route along roads. Returns false when there is no connected path, which is
        /// how the simulation discovers that a district has been cut off.
        /// </summary>
        public bool TryFindPath(Coord start, Coord goal, bool onFoot, List<Coord> result)
        {
            result.Clear();
            if (!_grid.InBounds(start) || !_grid.InBounds(goal)) return false;

            bool startOk = onFoot ? _roads.IsWalkable(start) : _roads.IsDrivable(start);
            bool goalOk = onFoot ? _roads.IsWalkable(goal) : _roads.IsDrivable(goal);
            if (!startOk || !goalOk) return false;

            if (start == goal)
            {
                result.Add(start);
                return true;
            }

            _currentGeneration++;
            _open.Clear();

            int startIndex = _grid.Index(start.X, start.Z);
            int goalIndex = _grid.Index(goal.X, goal.Z);

            Touch(startIndex);
            _gScore[startIndex] = 0f;
            _fScore[startIndex] = Heuristic(start, goal, onFoot);
            _cameFrom[startIndex] = -1;
            _open.Add(startIndex);
            _inOpen[startIndex] = true;

            int expansions = 0;

            while (_open.Count > 0)
            {
                if (++expansions > MaxExpansions) return false;

                int current = PopLowest();
                if (current == goalIndex)
                {
                    Reconstruct(current, result);
                    return true;
                }

                _closed[current] = true;
                Coord cc = new Coord(current % _grid.Width, current / _grid.Width);

                for (int d = 0; d < 4; d++)
                {
                    Coord n = cc + GridMath.Neighbors4[d];
                    if (!_grid.InBounds(n)) continue;

                    bool passable = onFoot ? _roads.IsWalkable(n) : _roads.IsDrivable(n);
                    if (!passable) continue;

                    int ni = _grid.Index(n.X, n.Z);
                    Touch(ni);
                    if (_closed[ni]) continue;

                    float step = _roads.TraversalCost(n, onFoot);
                    if (float.IsPositiveInfinity(step)) continue;

                    // Climbing a hill costs extra, which keeps traffic in the valleys.
                    float rise = Mathf.Abs(_grid.Get(n).Height - _grid.Get(cc).Height);
                    step += rise * 0.35f;

                    float tentative = _gScore[current] + step;
                    if (tentative >= _gScore[ni]) continue;

                    _cameFrom[ni] = current;
                    _gScore[ni] = tentative;
                    _fScore[ni] = tentative + Heuristic(n, goal, onFoot);
                    if (!_inOpen[ni])
                    {
                        _open.Add(ni);
                        _inOpen[ni] = true;
                    }
                }
            }

            return false;
        }

        /// <summary>Lazily resets a node the first time this query touches it.</summary>
        private void Touch(int index)
        {
            if (_generation[index] == _currentGeneration) return;
            _generation[index] = _currentGeneration;
            _gScore[index] = float.MaxValue;
            _fScore[index] = float.MaxValue;
            _cameFrom[index] = -1;
            _closed[index] = false;
            _inOpen[index] = false;
        }

        /// <summary>
        /// Linear scan of the open list. With the small open sets a tile grid produces this
        /// beats a binary heap in practice and keeps the code honest.
        /// </summary>
        private int PopLowest()
        {
            int bestSlot = 0;
            float best = float.MaxValue;
            for (int i = 0; i < _open.Count; i++)
            {
                float f = _fScore[_open[i]];
                if (f < best)
                {
                    best = f;
                    bestSlot = i;
                }
            }
            int node = _open[bestSlot];
            _open[bestSlot] = _open[_open.Count - 1];
            _open.RemoveAt(_open.Count - 1);
            _inOpen[node] = false;
            return node;
        }

        private float Heuristic(Coord from, Coord to, bool onFoot)
        {
            // Manhattan, scaled by the best speed available, so the heuristic stays admissible.
            float bestSpeed = onFoot ? 0.9f : 6.0f;
            return GridMath.ManhattanDistance(from, to) / bestSpeed;
        }

        private void Reconstruct(int goalIndex, List<Coord> result)
        {
            int current = goalIndex;
            while (current >= 0)
            {
                result.Add(new Coord(current % _grid.Width, current / _grid.Width));
                current = _cameFrom[current];
            }
            result.Reverse();
        }

        /// <summary>
        /// Nearest road tile to a position, searched outwards. Agents use this to get from a
        /// building's doorstep onto the network.
        /// </summary>
        public bool TryFindNearestRoad(Coord from, bool onFoot, int maxRadius, out Coord road)
        {
            for (int r = 0; r <= maxRadius; r++)
            {
                for (int dz = -r; dz <= r; dz++)
                {
                    for (int dx = -r; dx <= r; dx++)
                    {
                        if (Mathf.Max(Mathf.Abs(dx), Mathf.Abs(dz)) != r) continue;
                        Coord c = new Coord(from.X + dx, from.Z + dz);
                        if (!_grid.InBounds(c)) continue;
                        if (onFoot ? _roads.IsWalkable(c) : _roads.IsDrivable(c))
                        {
                            road = c;
                            return true;
                        }
                    }
                }
            }
            road = Coord.Invalid;
            return false;
        }
    }
}
