using System.Collections.Generic;
using UnityEngine;

namespace Cityscape.Util
{
    /// <summary>
    /// A plain GameObject pool. Thousands of citizens and cars spawn and despawn as the city
    /// changes shape, and allocating those every time is the quickest way to make the frame
    /// time spiky, so they get recycled instead.
    /// </summary>
    public sealed class GameObjectPool
    {
        private readonly Stack<GameObject> _idle = new Stack<GameObject>();
        private readonly Transform _parent;
        private readonly System.Func<GameObject> _factory;
        private int _created;

        public int CreatedCount { get { return _created; } }
        public int IdleCount { get { return _idle.Count; } }

        public GameObjectPool(System.Func<GameObject> factory, Transform parent, int prewarm = 0)
        {
            _factory = factory;
            _parent = parent;
            for (int i = 0; i < prewarm; i++)
            {
                GameObject go = Create();
                go.SetActive(false);
                _idle.Push(go);
            }
        }

        private GameObject Create()
        {
            GameObject go = _factory();
            _created++;
            if (_parent != null) go.transform.SetParent(_parent, false);
            return go;
        }

        public GameObject Rent()
        {
            GameObject go = _idle.Count > 0 ? _idle.Pop() : Create();
            go.SetActive(true);
            return go;
        }

        public void Return(GameObject go)
        {
            if (go == null) return;
            go.SetActive(false);
            if (_parent != null && go.transform.parent != _parent)
                go.transform.SetParent(_parent, false);
            _idle.Push(go);
        }

        public void Clear(bool destroy = true)
        {
            while (_idle.Count > 0)
            {
                GameObject go = _idle.Pop();
                if (destroy && go != null) Object.Destroy(go);
            }
        }
    }

    /// <summary>Pool for plain C# objects - path node lists, mesh scratch buffers and the like.</summary>
    public sealed class Pool<T> where T : class, new()
    {
        private readonly Stack<T> _idle = new Stack<T>();
        private readonly System.Action<T> _reset;

        public Pool(System.Action<T> reset = null, int prewarm = 0)
        {
            _reset = reset;
            for (int i = 0; i < prewarm; i++) _idle.Push(new T());
        }

        public T Rent()
        {
            return _idle.Count > 0 ? _idle.Pop() : new T();
        }

        public void Return(T item)
        {
            if (item == null) return;
            if (_reset != null) _reset(item);
            _idle.Push(item);
        }
    }
}
