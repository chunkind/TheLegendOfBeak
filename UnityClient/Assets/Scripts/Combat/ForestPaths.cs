using System;
using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    // 닭마다 길을 다시 찾지 않고, 하리가 칸을 옮긴 순간 한 번만 거꾸로 탐색한다.
    internal sealed class ForestPaths
    {
        public static readonly Vector2Int[] Steps =
            { Vector2Int.down, Vector2Int.up, Vector2Int.left, Vector2Int.right };
        public const int Sight = 10;
        readonly int width, height;
        readonly bool[] open;
        readonly RectInt[] safe;
        readonly int[] cost;
        readonly Vector2Int[] queue;
        int visited;
        Vector2Int goal = new(-1, -1);
        public readonly List<Vector2Int> Spawns = new();

        public ForestPaths(VillageMap map, RectInt[] safe, RectInt[] noSpawn, Vector2Int entrance)
        {
            this.safe = safe;
            width = map.size.x;
            height = map.size.y;
            int size = width * height;
            open = new bool[size];
            cost = new int[size];
            Array.Fill(cost, int.MaxValue);
            queue = new Vector2Int[size];
            // 충돌 타일맵을 직접 읽어 에디터에서 바꾼 길도 반영한다. 타일 배열은 맨 아래 행부터 온다.
            var tiles = map.collision.GetTilesBlock(new BoundsInt(0, -height, 0, width, height, 1));
            for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                open[y * width + x] = !tiles[(height - y - 1) * width + x];

            // 하리가 갈 수 없는 나무 사이의 고립된 빈칸에는 생성하지 않는다.
            Flood(entrance, true);
            for (int i = 0; i < visited; ++i)
            {
                var cell = queue[i];
                if (!Safe(cell) && !Inside(noSpawn, cell)) Spawns.Add(cell);
            }
            Clear();
        }

        public bool Safe(Vector2Int cell) => Inside(safe, cell);

        static bool Inside(RectInt[] zones, Vector2Int cell)
        {
            foreach (var zone in zones)
                if (zone.Contains(cell)) return true;
            return false;
        }

        int Index(Vector2Int cell) => cell.y * width + cell.x;
        bool Passable(Vector2Int cell) => (uint)cell.x < width && (uint)cell.y < height && open[Index(cell)];

        public int Cost(Vector2Int cell) => Passable(cell) ? cost[Index(cell)] : int.MaxValue;

        public bool ClearLine(Vector2 a, Vector2 b)
        {
            // 공격 방향과 직각으로 조금 어긋난 상대라도 모서리 너머로 타격하지 않는다.
            int steps = Mathf.CeilToInt((b - a).magnitude * 8);
            for (int i = 1; i < steps; i++)
            {
                var tile = VillageMap.Cell(Vector2.Lerp(a, b, (float)i / steps));
                if (!Passable(tile) || Safe(tile)) return false;
            }
            return true;
        }

        public void Follow(Vector2Int cell)
        {
            if (goal == cell) return;
            goal = cell;
            Clear();
            if (!Safe(cell)) Flood(cell, false);
        }

        void Clear()
        {
            for (int i = 0; i < visited; ++i) cost[Index(queue[i])] = int.MaxValue;
            visited = 0;
        }

        void Flood(Vector2Int start, bool spawning)
        {
            if (!Passable(start)) return;
            queue[visited++] = start;
            cost[Index(start)] = 0;
            for (int i = 0; i < visited; ++i)
            {
                Vector2Int cell = queue[i];
                int distance = cost[Index(cell)] + 1;
                // 추적할 때만 탐색 거리를 제한한다. 좁은 길의 장애물을 돌아갈 여유를 둔다.
                if (!spawning && distance > Sight * 2) continue;
                foreach (var step in Steps)
                {
                    var next = cell + step;
                    if (!Passable(next) || cost[Index(next)] != int.MaxValue || (!spawning && Safe(next))) continue;
                    cost[Index(next)] = distance;
                    queue[visited++] = next;
                }
            }
        }
    }
}
