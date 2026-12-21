using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Meshes;
using Cityscape.Util;

namespace Cityscape.Agents
{
    /// <summary>
    /// A person. Has a home, usually a job, and a daily routine - out in the morning, back in
    /// the evening, errands in between. They are not a simulation of the population (the
    /// population system handles that); they are the visible evidence of it, which is why they
    /// are spawned in proportion to the real figures rather than one per resident.
    /// </summary>
    public sealed class CitizenAgent : CityAgent
    {
        public enum Activity
        {
            AtHome = 0,
            TravellingToWork,
            AtWork,
            TravellingHome,
            Wandering,
            Shopping
        }

        public BuildingInstance Home;
        public BuildingInstance Work;
        public CitizenRole Role = CitizenRole.Resident;
        public Activity State = Activity.AtHome;

        private float _bobPhase;
        private float _idleTimer;
        private Transform _model;
        private float _baseY;

        public void Setup(Transform model, CitizenRole role, int seed)
        {
            _model = model;
            Role = role;
            IsOnFoot = true;
            LaneOffset = 0.26f;
            TurnRate = 720f;

            var rng = new Rng(seed);
            BaseSpeed = rng.Range(0.55f, 0.95f);
            if (role == CitizenRole.Child) BaseSpeed *= 1.15f;
            _bobPhase = rng.Range(0f, Mathf.PI * 2f);
        }

        private void Update()
        {
            float dt = Time.deltaTime;
            if (dt <= 0f) return;

            if (HasPath)
            {
                bool arrived = FollowPath(dt);
                ReportTraffic(0.08f, dt);
                AnimateWalk(dt);

                if (arrived) OnArrived();
            }
            else
            {
                _idleTimer -= dt;
                AnimateIdle(dt);
                if (_idleTimer <= 0f && Manager != null) Manager.RequestCitizenJourney(this);
            }
        }

        private void OnArrived()
        {
            switch (State)
            {
                case Activity.TravellingToWork:
                    State = Activity.AtWork;
                    _idleTimer = Random.Range(8f, 22f);
                    Hide(true);
                    break;

                case Activity.TravellingHome:
                    State = Activity.AtHome;
                    _idleTimer = Random.Range(10f, 30f);
                    Hide(true);
                    break;

                default:
                    State = Activity.AtHome;
                    _idleTimer = Random.Range(3f, 10f);
                    break;
            }
        }

        /// <summary>Hides the model when the citizen is "inside", rather than despawning them.</summary>
        public void Hide(bool hidden)
        {
            if (_model != null) _model.gameObject.SetActive(!hidden);
        }

        /// <summary>
        /// A bob and a lean. At this scale a full skeletal walk cycle would be invisible, but
        /// without any motion at all people read as sliding statues.
        /// </summary>
        private void AnimateWalk(float dt)
        {
            if (_model == null) return;
            Hide(false);

            if (AccessibilitySettings.Instance.ReduceMotion)
            {
                _model.localPosition = Vector3.zero;
                _model.localRotation = Quaternion.identity;
                return;
            }

            float speed = Velocity.magnitude;
            _bobPhase += dt * (6f + speed * 5f);

            float bob = Mathf.Abs(Mathf.Sin(_bobPhase)) * 0.018f;
            float sway = Mathf.Sin(_bobPhase * 0.5f) * 3.2f;

            _model.localPosition = new Vector3(0f, bob, 0f);
            _model.localRotation = Quaternion.Euler(0f, 0f, sway);
        }

        private void AnimateIdle(float dt)
        {
            if (_model == null) return;
            if (AccessibilitySettings.Instance.ReduceMotion) return;

            _bobPhase += dt * 1.1f;
            _model.localPosition = new Vector3(0f, Mathf.Sin(_bobPhase) * 0.004f, 0f);
            _model.localRotation = Quaternion.identity;
        }

        public override void Recycle()
        {
            base.Recycle();
            Home = null;
            Work = null;
            State = Activity.AtHome;
            _idleTimer = 0f;
            Hide(false);
        }
    }
}
