using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Agents
{
    /// <summary>
    /// An aeroplane. Flies a full circuit: taxis down the runway, rotates, climbs out, circles
    /// the city at altitude, then turns onto final approach and lands back on a runway.
    ///
    /// It is a state machine rather than a path follower, because aircraft do not use the road
    /// graph and the interesting part is the vertical profile.
    /// </summary>
    public sealed class AircraftAgent : MonoBehaviour
    {
        public enum Phase
        {
            Parked = 0,
            TakeoffRoll,
            Climb,
            Cruise,
            Approach,
            LandingRoll
        }

        public AircraftKind Kind = AircraftKind.Airliner;
        public Phase State = Phase.Parked;

        private WorldGrid _grid;
        private AgentManager _manager;

        private Vector3 _runwayStart;
        private Vector3 _runwayEnd;
        private Vector3 _circuitCentre;
        private float _circuitRadius = 70f;
        private float _circuitAngle;
        private float _cruiseAltitude = 60f;
        private float _speed;
        private float _targetSpeed;
        private float _phaseTimer;
        private Transform _propeller;

        public void Bind(AgentManager manager, WorldGrid grid)
        {
            _manager = manager;
            _grid = grid;
        }

        public void Setup(AircraftKind kind, Transform propeller, int seed)
        {
            Kind = kind;
            _propeller = propeller;

            var rng = new Rng(seed);
            switch (kind)
            {
                case AircraftKind.PropPlane:
                case AircraftKind.CropDuster:
                    _cruiseAltitude = rng.Range(22f, 38f);
                    _targetSpeed = rng.Range(9f, 14f);
                    _circuitRadius = rng.Range(45f, 70f);
                    break;
                case AircraftKind.Helicopter:
                    _cruiseAltitude = rng.Range(14f, 26f);
                    _targetSpeed = rng.Range(5f, 9f);
                    _circuitRadius = rng.Range(25f, 50f);
                    break;
                default:
                    _cruiseAltitude = rng.Range(55f, 85f);
                    _targetSpeed = rng.Range(18f, 26f);
                    _circuitRadius = rng.Range(80f, 130f);
                    break;
            }
            _circuitAngle = rng.Range(0f, Mathf.PI * 2f);
        }

        /// <summary>Starts a departure from the given runway.</summary>
        public void BeginDeparture(Vector3 runwayStart, Vector3 runwayEnd, Vector3 circuitCentre)
        {
            _runwayStart = runwayStart;
            _runwayEnd = runwayEnd;
            _circuitCentre = circuitCentre;

            transform.position = runwayStart;
            Vector3 heading = (runwayEnd - runwayStart).normalized;
            if (heading.sqrMagnitude > 0.001f)
                transform.rotation = Quaternion.LookRotation(heading, Vector3.up);

            State = Kind == AircraftKind.Helicopter ? Phase.Climb : Phase.TakeoffRoll;
            _speed = Kind == AircraftKind.Helicopter ? 1f : 0.5f;
            _phaseTimer = 0f;
        }

        private void Update()
        {
            float dt = Time.deltaTime;
            if (dt <= 0f) return;

            _phaseTimer += dt;
            SpinPropeller(dt);

            switch (State)
            {
                case Phase.TakeoffRoll: UpdateTakeoffRoll(dt); break;
                case Phase.Climb: UpdateClimb(dt); break;
                case Phase.Cruise: UpdateCruise(dt); break;
                case Phase.Approach: UpdateApproach(dt); break;
                case Phase.LandingRoll: UpdateLandingRoll(dt); break;
            }
        }

        private void SpinPropeller(float dt)
        {
            if (_propeller == null) return;
            float rpm = State == Phase.Parked ? 120f : 1400f;
            _propeller.Rotate(Vector3.forward, rpm * dt, Space.Self);
        }

        private void UpdateTakeoffRoll(float dt)
        {
            _speed = Mathf.MoveTowards(_speed, _targetSpeed, dt * 7f);
            transform.position += transform.forward * _speed * dt;

            // Stay on the tarmac until rotation speed.
            Vector3 p = transform.position;
            p.y = _grid.SampleHeight(p) + 0.8f;
            transform.position = p;

            if (_speed > _targetSpeed * 0.7f || Vector3.Distance(transform.position, _runwayStart) > 24f)
            {
                State = Phase.Climb;
                _phaseTimer = 0f;
            }
        }

        private void UpdateClimb(float dt)
        {
            _speed = Mathf.MoveTowards(_speed, _targetSpeed, dt * 4f);

            float groundY = _grid.SampleHeight(transform.position);
            float targetY = groundY + _cruiseAltitude;
            float climbRate = Kind == AircraftKind.Helicopter ? 6f : 9f;

            Vector3 p = transform.position + transform.forward * _speed * dt;
            p.y = Mathf.MoveTowards(p.y, targetY, climbRate * dt);
            transform.position = p;

            // Nose up during the climb.
            float pitch = Mathf.Lerp(-11f, 0f, Mathf.InverseLerp(groundY + 4f, targetY, p.y));
            ApplyAttitude(pitch, 0f, dt);

            if (p.y >= targetY - 1.5f)
            {
                State = Phase.Cruise;
                _phaseTimer = 0f;

                // Pick up the circuit at whatever angle we happen to be at.
                Vector3 offset = transform.position - _circuitCentre;
                _circuitAngle = Mathf.Atan2(offset.z, offset.x);
            }
        }

        private void UpdateCruise(float dt)
        {
            _speed = Mathf.MoveTowards(_speed, _targetSpeed, dt * 2f);

            // Fly the circle.
            _circuitAngle += (_speed / Mathf.Max(10f, _circuitRadius)) * dt;

            Vector3 target = _circuitCentre + new Vector3(
                Mathf.Cos(_circuitAngle) * _circuitRadius,
                0f,
                Mathf.Sin(_circuitAngle) * _circuitRadius);
            target.y = _grid.SampleHeight(target) + _cruiseAltitude;

            Vector3 toTarget = target - transform.position;
            transform.position += toTarget.normalized * _speed * dt;

            if (toTarget.sqrMagnitude > 0.01f)
            {
                Quaternion look = Quaternion.LookRotation(toTarget.normalized, Vector3.up);
                transform.rotation = Quaternion.RotateTowards(transform.rotation, look, 40f * dt);
            }

            // Bank into the turn, which is most of what sells circling flight.
            ApplyAttitude(0f, 18f, dt);

            // A few laps, then come home.
            if (_phaseTimer > Random.Range(40f, 110f))
            {
                State = Phase.Approach;
                _phaseTimer = 0f;
            }
        }

        private void UpdateApproach(float dt)
        {
            // Aim for a point short of the runway threshold, then the threshold itself.
            Vector3 heading = (_runwayEnd - _runwayStart).normalized;
            Vector3 threshold = _runwayStart - heading * 6f;
            Vector3 target = threshold;

            float distance = Vector3.Distance(transform.position, target);
            float glideAltitude = Mathf.Lerp(2f, _cruiseAltitude, Mathf.Clamp01(distance / 160f));
            target.y = _grid.SampleHeight(target) + glideAltitude;

            Vector3 toTarget = target - transform.position;
            _speed = Mathf.MoveTowards(_speed, _targetSpeed * 0.62f, dt * 2.5f);
            transform.position += toTarget.normalized * _speed * dt;

            if (toTarget.sqrMagnitude > 0.01f)
            {
                Quaternion look = Quaternion.LookRotation(toTarget.normalized, Vector3.up);
                transform.rotation = Quaternion.RotateTowards(transform.rotation, look, 50f * dt);
            }

            ApplyAttitude(4f, 0f, dt);

            if (distance < 8f)
            {
                State = Kind == AircraftKind.Helicopter ? Phase.Parked : Phase.LandingRoll;
                _phaseTimer = 0f;
                if (State == Phase.Parked && _manager != null) _manager.OnAircraftLanded(this);
            }
        }

        private void UpdateLandingRoll(float dt)
        {
            _speed = Mathf.MoveTowards(_speed, 0f, dt * 6f);
            transform.position += transform.forward * _speed * dt;

            Vector3 p = transform.position;
            p.y = Mathf.MoveTowards(p.y, _grid.SampleHeight(p) + 0.8f, 6f * dt);
            transform.position = p;

            ApplyAttitude(0f, 0f, dt);

            if (_speed < 0.4f)
            {
                State = Phase.Parked;
                if (_manager != null) _manager.OnAircraftLanded(this);
            }
        }

        /// <summary>Blends pitch and bank into the current heading.</summary>
        private void ApplyAttitude(float pitch, float bank, float dt)
        {
            Vector3 euler = transform.rotation.eulerAngles;
            Quaternion target = Quaternion.Euler(pitch, euler.y, -bank);
            transform.rotation = Quaternion.Slerp(transform.rotation, target, dt * 2.2f);
        }
    }
}
