using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Agents
{
    /// <summary>
    /// Shared behaviour for anything that moves along the road network. Subclasses supply the
    /// speed, the look and what to do when a journey finishes; the path following, the ground
    /// hugging and the corner smoothing live here.
    /// </summary>
    public abstract class CityAgent : MonoBehaviour
    {
        protected WorldGrid Grid;
        protected RoadNetwork Roads;
        protected Pathfinder Finder;
        protected AgentManager Manager;

        protected readonly List<Coord> Path = new List<Coord>(64);
        protected int PathIndex;

        /// <summary>Tiles per second at the top of its range.</summary>
        public float BaseSpeed = 2.4f;

        /// <summary>How far to the right of the centre line this agent travels, in tiles.</summary>
        public float LaneOffset = 0.18f;

        /// <summary>Degrees per second the agent may turn.</summary>
        public float TurnRate = 540f;

        public bool IsOnFoot { get; protected set; }
        public bool HasPath { get { return PathIndex < Path.Count; } }

        private Vector3 _velocity;
        private float _stuckTimer;

        public void Bind(AgentManager manager, WorldGrid grid, RoadNetwork roads, Pathfinder finder)
        {
            Manager = manager;
            Grid = grid;
            Roads = roads;
            Finder = finder;
        }

        /// <summary>Starts a journey. Returns false if no route exists.</summary>
        public bool SetDestination(Coord from, Coord to)
        {
            if (!Finder.TryFindPath(from, to, IsOnFoot, Path))
            {
                PathIndex = 0;
                Path.Clear();
                return false;
            }
            PathIndex = 0;
            _stuckTimer = 0f;
            return true;
        }

        public void ClearPath()
        {
            Path.Clear();
            PathIndex = 0;
        }

        /// <summary>
        /// Moves along the path. Returns true on the frame the destination is reached, which is
        /// when the subclass decides what to do next.
        /// </summary>
        protected bool FollowPath(float deltaTime)
        {
            if (!HasPath) return false;

            Coord target = Path[PathIndex];
            Vector3 targetPos = PositionOnTile(target, PathIndex);

            Vector3 flatCurrent = new Vector3(transform.position.x, 0f, transform.position.z);
            Vector3 flatTarget = new Vector3(targetPos.x, 0f, targetPos.z);
            Vector3 toTarget = flatTarget - flatCurrent;
            float distance = toTarget.magnitude;

            float speed = CurrentSpeed(target);

            if (distance < 0.08f)
            {
                PathIndex++;
                if (!HasPath) return true;
                return false;
            }

            Vector3 direction = toTarget / Mathf.Max(distance, 0.0001f);
            Vector3 step = direction * speed * deltaTime;

            if (step.magnitude > distance) step = toTarget;

            Vector3 next = transform.position + step;
            next.y = SurfaceHeight(next);
            transform.position = next;

            _velocity = step / Mathf.Max(deltaTime, 0.0001f);
            FaceDirection(direction, deltaTime);

            // If a road is bulldozed under an agent it can end up unable to progress; give up
            // after a few seconds rather than vibrating in place forever.
            if (speed < 0.05f)
            {
                _stuckTimer += deltaTime;
                if (_stuckTimer > 6f)
                {
                    ClearPath();
                    return true;
                }
            }
            else _stuckTimer = 0f;

            return false;
        }

        /// <summary>
        /// Position to aim at within a tile. Offsetting to the right of travel is what makes
        /// traffic form two visible streams rather than one line down the middle.
        /// </summary>
        protected virtual Vector3 PositionOnTile(Coord tile, int index)
        {
            Vector3 centre = GridMath.TileCenter(tile, 0f);
            centre.y = Roads.HasRoad(tile) ? Roads.SurfaceY(tile) : Grid.Get(tile).Height;

            if (LaneOffset <= 0.0001f) return centre;

            // Work out travel direction from the path so the offset is consistent along a run.
            Coord previous = index > 0 ? Path[index - 1] : tile;
            Coord next = index + 1 < Path.Count ? Path[index + 1] : tile;
            Vector3 heading = new Vector3(next.X - previous.X, 0f, next.Z - previous.Z);
            if (heading.sqrMagnitude < 0.01f) heading = transform.forward;
            heading.Normalize();

            Vector3 right = new Vector3(heading.z, 0f, -heading.x);
            return centre + right * LaneOffset;
        }

        protected virtual float CurrentSpeed(Coord tile)
        {
            if (IsOnFoot) return BaseSpeed;

            float limit = Roads.SpeedLimit(tile);
            float congestion = Roads.CongestionAt(tile);
            return Mathf.Min(BaseSpeed, limit) * Mathf.Lerp(1f, 0.25f, congestion);
        }

        protected virtual float SurfaceHeight(Vector3 position)
        {
            Coord c = GridMath.WorldToTile(position);
            if (Roads.HasRoad(c)) return Roads.SurfaceY(c);
            return Grid.SampleHeight(position);
        }

        protected void FaceDirection(Vector3 direction, float deltaTime)
        {
            if (direction.sqrMagnitude < 0.0001f) return;
            Quaternion target = Quaternion.LookRotation(direction, Vector3.up);
            transform.rotation = Quaternion.RotateTowards(transform.rotation, target, TurnRate * deltaTime);
        }

        public Vector3 Velocity { get { return _velocity; } }

        /// <summary>Reports this agent's presence to the road network, for the traffic overlay.</summary>
        protected void ReportTraffic(float weight, float deltaTime)
        {
            if (!HasPath) return;
            Roads.ReportTraffic(Path[Mathf.Min(PathIndex, Path.Count - 1)], weight * deltaTime);
        }

        /// <summary>Called by the manager when the agent is recycled back into the pool.</summary>
        public virtual void Recycle()
        {
            ClearPath();
            _velocity = Vector3.zero;
            _stuckTimer = 0f;
        }
    }
}
