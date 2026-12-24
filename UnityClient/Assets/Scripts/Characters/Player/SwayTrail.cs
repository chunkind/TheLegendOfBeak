using UnityEngine;

namespace Beak.World
{
    // 스웨이가 실제로 지나간 위치에만 잔상을 찍는다. 한 번 만든 렌더러는 다음 회피에도 재사용한다.
    internal sealed class SwayTrail
    {
        const int Count = 3;
        const float Spacing = 14f, Clearance = 8f, Lifetime = .14f;
        readonly SpriteRenderer[] source;
        readonly Echo[] echoes = new Echo[Count];
        Vector3 origin;
        float previousDistance;
        int emitted;
        bool recording;

        internal SwayTrail(params SpriteRenderer[] source)
        {
            this.source = source;
        }

        internal void Begin()
        {
            Clear();
            origin = source[0].transform.position;
            recording = true;
        }

        internal void Clear()
        {
            for (int i = 0; i < emitted; i++) echoes[i].Hide();
            emitted = 0;
            previousDistance = 0;
            recording = false;
        }

        internal void Draw(bool swaying)
        {
            if (!recording && emitted == 0) return;
            double now = Time.timeAsDouble;
            if (recording && (!swaying || emitted == Count)) recording = false;
            if (recording)
            {
                Vector3 travel = (source[0].transform.position - origin) * VillageMap.PixelsPerCell;
                float distance = travel.magnitude;
                // 본체가 8px 이상 벗어나야 잔상이 보인다. 낮은 프레임률에서도 간격을 일정하게 둔다.
                while (emitted < Count && distance >= emitted * Spacing + Clearance)
                {
                    float offset = emitted * Spacing;
                    Vector3 position = origin + (Vector3)Vector3Int.RoundToInt(travel * (offset / distance)) /
                        (float)VillageMap.PixelsPerCell;
                    float fraction = Mathf.InverseLerp(previousDistance, distance, offset + Clearance);
                    double born = now - (1f - fraction) * Mathf.Min(Time.deltaTime, PlayerOutfit.SwayDuration);
                    var echo = echoes[emitted] ??= new Echo(source, emitted);
                    echo.Show(source, position, born);
                    emitted++;
                }
                previousDistance = distance;
            }

            bool visible = false;
            for (int i = 0; i < emitted; i++) visible |= echoes[i].Fade(now);
            if (!visible && !recording) emitted = 0;
        }

        sealed class Echo
        {
            readonly SpriteRenderer[] layers;
            readonly Transform root;
            Vector3 anchor;
            double born;

            internal Echo(SpriteRenderer[] source, int index)
            {
                layers = new SpriteRenderer[source.Length];
                // 본체의 정렬 그룹 안에서 그림자(-1)보다 뒤에 두고, 새 잔상이 앞에 오게 한다.
                int order = -1 - (Count - index) * layers.Length;
                for (int i = 0; i < layers.Length; i++)
                {
                    var layer = layers[i] = new GameObject(i == 0 ? "Sway trail" : source[i].name)
                        .AddComponent<SpriteRenderer>();
                    layer.transform.SetParent(i == 0 ? source[0].transform : root, false);
                    if (i == 0) root = layer.transform;
                    layer.gameObject.layer = source[i].gameObject.layer;
                    layer.sortingLayerID = source[i].sortingLayerID;
                    layer.sortingOrder = order + i;
                }
            }

            internal void Show(SpriteRenderer[] source, Vector3 position, double time)
            {
                anchor = position;
                born = time;
                for (int i = 0; i < layers.Length; i++)
                {
                    layers[i].sharedMaterial = source[i].sharedMaterial;
                    layers[i].sprite = source[i].sprite;
                }
                root.gameObject.SetActive(true);
            }

            internal bool Fade(double now)
            {
                if (!root.gameObject.activeSelf) return false;
                float age = (float)(now - born) / Lifetime;
                if (age >= 1f)
                {
                    Hide();
                    return false;
                }
                // 부모가 다음 동작으로 움직여도 잔상은 처음 찍힌 자리에 남는다.
                root.position = anchor;
                var tint = new Color(.45f, .9f, 1f, .38f * (1f - age));
                foreach (var layer in layers) layer.color = tint;
                return true;
            }

            internal void Hide() => root.gameObject.SetActive(false);
        }
    }
}
