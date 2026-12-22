using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    // 바탕을 원본 픽셀 단위로 그려 슬롯의 크기와 관계없이 테두리는 한 픽셀로 유지한다.
    [RequireComponent(typeof(CanvasRenderer))]
    public sealed class QuickSlotFrame : MaskableGraphic
    {
        public bool round;
        public bool Equipped { get; set; }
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
            if (!Equipped) return;

            // 장착 표시는 작은 픽셀마다 별도 UI 오브젝트를 만들지 않고 테두리와 함께 그린다.
            float x = -size * .5f + 12;
            float y = rectTransform.rect.height * .5f - 12;
            var gold = new Color32(255, 213, 123, 255);
            Quad(mesh, x - 7, y - 7, x + 7, y + 7, new Color32(31, 69, 63, 255));
            for (int i = 0; i < 4; i++) Quad(mesh, x - 5 + i, y - i, x - 3 + i, y - i + 2, gold);
            for (int i = 0; i < 7; i++) Quad(mesh, x - 2 + i, y - 3 + i, x + i, y - 1 + i, gold);
        }

        static void Quad(VertexHelper mesh, float left, float bottom, float right, float top, Color32 tint)
        {
            int n = mesh.currentVertCount;
            mesh.AddVert(new Vector3(left, bottom), tint, Vector2.zero);
            mesh.AddVert(new Vector3(left, top), tint, Vector2.zero);
            mesh.AddVert(new Vector3(right, top), tint, Vector2.zero);
            mesh.AddVert(new Vector3(right, bottom), tint, Vector2.zero);
            mesh.AddTriangle(n, n + 1, n + 2);
            mesh.AddTriangle(n, n + 2, n + 3);
        }

        void Layer(VertexHelper mesh, int size, int inset, int lift, Color32 tint)
        {
            float half = size * .5f - inset;
            float mid = lift * .5f;
            float height = round ? half : rectTransform.rect.height * .5f - inset;
            int radius = Mathf.RoundToInt(height - mid);
            int previous = -1, start = -radius;
            // 폭이 같은 줄을 묶어 한 사각형으로 보낸다. 둥근 버튼에도 보간을 넣지 않는다.
            for (int y = -radius; y <= radius; y++)
            {
                float dy = Mathf.Abs(y + .5f);
                int width = y == radius ? 0 : round
                    ? Mathf.RoundToInt(Mathf.Sqrt(radius * radius - dy * dy))
                    : (int)half - (dy > radius - 1 ? 2 : dy > radius - 3 ? 1 : 0);
                if (previous == width) continue;
                if (previous > 0) Quad(mesh, -previous, start + mid, previous, y + mid, tint);
                start = y;
                previous = width;
            }
        }
    }
}
