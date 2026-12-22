using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    // 지도마다 탐색 버퍼를 하나만 두고 출발할 때와 길이 막혔을 때만 최단 경로를 찾는다.
    internal sealed class ResidentRoutes
    {
        readonly VillageMap map;
        readonly Vector2Int[,] parent;
        readonly int[,] visited;
        readonly Queue<Vector2Int> open = new();
        readonly Dictionary<int, Vector2Int> doors = new();
        readonly HashSet<Vector2Int> thresholds = new();
        static readonly Vector2Int[] Steps = { Vector2Int.up, Vector2Int.down, Vector2Int.right, Vector2Int.left };
        int search;

        public ResidentRoutes(VillageMap map)
        {
            this.map = map;
            parent = new Vector2Int[map.size.x, map.size.y];
            visited = new int[map.size.x, map.size.y];
            // 절벽마을에는 실내가 아직 연결되지 않은 문도 있어 전체 출입구를 사용한다.
            foreach (var portal in map.portals.GetComponentsInChildren<VillagePortal>(true))
            {
                var cell = VillageMap.Cell(portal.transform.localPosition);
                thresholds.Add(cell);
                if (portal.direction == Vector2Int.up) doors.TryAdd(portal.destinationMap, cell);
            }
        }

        public bool Door(int id, out Vector2Int cell) => doors.TryGetValue(id, out cell);

        public bool Find(Vector2Int start, Vector2Int goal, Stack<Vector2Int> path, bool entering)
        {
            path.Clear();
            open.Clear();
            open.Enqueue(start);
            visited[start.x, start.y] = ++search;
            var player = map.LocalPlayer;
            bool occupied = entering && player && player.Occupies(VillageMap.Center(goal));
            while (open.Count > 0)
            {
                var cell = open.Dequeue();
                var d = cell - goal;
                if (cell == goal || (occupied && d.y >= 0 && Mathf.Abs(d.x) + d.y == 1))
                {
                    while (cell != start)
                    {
                        path.Push(cell);
                        cell = parent[cell.x, cell.y];
                    }
                    return true;
                }
                foreach (var step in Steps)
                {
                    var next = cell + step;
                    if ((uint)next.x >= map.size.x || (uint)next.y >= map.size.y ||
                        visited[next.x, next.y] == search) continue;
                    visited[next.x, next.y] = search;
                    if (map.IsBlocked(next) || thresholds.Contains(next) && next != goal ||
                        player && player.Occupies(VillageMap.Center(next))) continue;
                    parent[next.x, next.y] = cell;
                    open.Enqueue(next);
                }
            }
            return false;
        }
    }
}
