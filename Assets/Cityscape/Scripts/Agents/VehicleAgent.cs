using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Meshes;
using Cityscape.Util;

namespace Cityscape.Agents
{
    /// <summary>
    /// A road vehicle. Private cars make up most of the traffic; buses, lorries and tractors
    /// run their own routes; emergency vehicles are dispatched to incidents and get to ignore
    /// congestion, which is why a fire engine visibly cuts through a jam.
    /// </summary>
    public sealed class VehicleAgent : CityAgent
    {
        public enum Purpose
        {
            Commute = 0,
            Delivery,
            Service,
            Emergency,
            Farm,
            Transit
        }

        public VehicleKind Kind = VehicleKind.Car;
        public Purpose Role = Purpose.Commute;
        public BuildingInstance Origin;
        public BuildingInstance Destination;

        private float _idleTimer;
        private Transform _body;
        private float _bounce;

        public void Setup(Transform body, VehicleKind kind, Purpose purpose, int seed)
        {
            _body = body;
            Kind = kind;
            Role = purpose;
            IsOnFoot = false;

            var rng = new Rng(seed);

            switch (kind)
            {
                case VehicleKind.Bus:
                case VehicleKind.Truck:
                    BaseSpeed = rng.Range(1.8f, 2.4f);
                    LaneOffset = 0.2f;
                    break;
                case VehicleKind.Tractor:
                case VehicleKind.Harvester:
                    BaseSpeed = rng.Range(0.8f, 1.3f);
                    LaneOffset = 0.2f;
                    break;
                case VehicleKind.FireEngine:
                case VehicleKind.Ambulance:
                case VehicleKind.PoliceCar:
                    BaseSpeed = rng.Range(3.4f, 4.4f);
                    LaneOffset = 0.14f;
                    break;
                default:
                    BaseSpeed = rng.Range(2.2f, 3.4f);
                    LaneOffset = 0.22f;
                    break;
            }

            TurnRate = 420f;
        }

        private void Update()
        {
            float dt = Time.deltaTime;
            if (dt <= 0f) return;

            if (HasPath)
            {
                bool arrived = FollowPath(dt);
                ReportTraffic(TrafficWeight(), dt);
                AnimateSuspension(dt);
                if (arrived) OnArrived();
            }
            else
            {
                _idleTimer -= dt;
                if (_idleTimer <= 0f && Manager != null) Manager.RequestVehicleJourney(this);
            }
        }

        private float TrafficWeight()
        {
            switch (Kind)
            {
                case VehicleKind.Bus: return 0.5f;
                case VehicleKind.Truck: return 0.7f;
                case VehicleKind.Harvester: return 0.6f;
                default: return 0.3f;
            }
        }

        /// <summary>Emergency vehicles are not slowed by traffic - they weave through it.</summary>
        protected override float CurrentSpeed(Util.Coord tile)
        {
            if (Role == Purpose.Emergency)
                return Mathf.Min(BaseSpeed, Roads.SpeedLimit(tile) * 1.3f);
            return base.CurrentSpeed(tile);
        }

        private void OnArrived()
        {
            _idleTimer = Random.Range(2f, 9f);

            if (Role == Purpose.Emergency && Manager != null)
                Manager.OnEmergencyArrived(this);
        }

        /// <summary>A little pitch and roll over bumps, scaled by speed.</summary>
        private void AnimateSuspension(float dt)
        {
            if (_body == null) return;
            if (Accessibility.AccessibilitySettings.Instance.ReduceMotion)
            {
                _body.localRotation = Quaternion.identity;
                return;
            }

            float speed = Velocity.magnitude;
            _bounce += dt * (3f + speed * 2.5f);

            float pitch = Mathf.Sin(_bounce) * 0.5f * Mathf.Clamp01(speed / 3f);
            float roll = Mathf.Sin(_bounce * 0.73f) * 0.7f * Mathf.Clamp01(speed / 3f);
            _body.localRotation = Quaternion.Euler(pitch, 0f, roll);
        }

        public override void Recycle()
        {
            base.Recycle();
            Origin = null;
            Destination = null;
            _idleTimer = 0f;
        }
    }
}
