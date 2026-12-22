using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    // 바탕을 원본 픽셀 단위로 그려 슬롯의 크기와 관계없이 테두리는 한 픽셀로 유지한다.
    public sealed class QuickSlotFrame : MaskableGraphic
    {
        public bool round;
        public Color32 edge, highlight, shadow, face;

        protected override void OnPopulateMesh(VertexHelper mesh)
        {
            mesh.Clear();
            int size = Mathf.RoundToInt(rectTransform.rect.width);
            Layer(mesh, size, 0, 0, edge);
            Layer(mesh, size, 1, 0, shadow);
            Layer(mesh, size, 1, 2, highlight);
            Layer(mesh, size, 3, 2, edge);
            Layer(mesh, size, 4, 2, face);
        }

        void Layer(VertexHelper mesh, int size, int inset, int lift, Color32 tint)
        {
            float half = size * .5f - inset;
            float mid = lift * .5f;
            int radius = Mathf.RoundToInt(half - mid);
            int previous = -1, start = -radius;
            // 폭이 같은 줄을 묶어 한 사각형으로 보낸다. 둥근 버튼에도 보간을 넣지 않는다.
            for (int y = -radius; y <= radius; y++)
            {
                float dy = Mathf.Abs(y + .5f);
                int width = y == radius ? 0 : round
                    ? Mathf.RoundToInt(Mathf.Sqrt(radius * radius - dy * dy))
                    : (int)half - (dy > radius - 1 ? 2 : dy > radius - 3 ? 1 : 0);
                if (previous == width) continue;
                if (previous > 0)
                {
                    int n = mesh.currentVertCount;
                    mesh.AddVert(new Vector3(-previous, start + mid), tint, Vector2.zero);
                    mesh.AddVert(new Vector3(-previous, y + mid), tint, Vector2.zero);
                    mesh.AddVert(new Vector3(previous, y + mid), tint, Vector2.zero);
                    mesh.AddVert(new Vector3(previous, start + mid), tint, Vector2.zero);
                    mesh.AddTriangle(n, n + 1, n + 2);
                    mesh.AddTriangle(n, n + 2, n + 3);
                }
                start = y;
                previous = width;
            }
        }
    }
}
