using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace Beak.World.Editor
{
    public static class ServerMapExport
    {
        [MenuItem("Tools/Cliff Village/Export Selected Map to Server")]
        static void Export()
        {
            var map = Selection.activeGameObject ? Selection.activeGameObject.GetComponentInParent<VillageMap>() : null;
            if (Application.isPlaying || !map || !map.collision || !map.portals)
                throw new InvalidDataException("편집 모드에서 내보낼 맵 또는 그 하위 오브젝트를 선택하세요.");
            string folder = Path.GetFullPath(Path.Combine(Application.dataPath, "../../Resources/Data"));
            if (!File.Exists(Path.Combine(folder, "Maps.txt"))) throw new DirectoryNotFoundException(folder);
            folder = Directory.CreateDirectory(Path.Combine(folder, "UnityMaps")).FullName;
            string path = Path.Combine(folder, map.mapId + ".txt");
            File.WriteAllText(path + ".tmp", Serialize(map), new UTF8Encoding(false));
            if (File.Exists(path)) File.Replace(path + ".tmp", path, null);
            else File.Move(path + ".tmp", path);
            Debug.Log($"충돌과 출입구 저장 완료. 서버를 재시작하세요. {path}", map);
        }

        public static string Serialize(VillageMap map)
        {
            var text = new StringBuilder();
            text.AppendLine($"BEAK1 {map.mapId} {map.size.x} {map.size.y}");
            for (int y = 0; y < map.size.y; y++)
            {
                for (int x = 0; x < map.size.x; x++)
                    text.Append(map.IsBlocked(new Vector2Int(x,y)) ? '1' : '0');
                text.AppendLine();
            }
            foreach (var p in map.portals.GetComponentsInChildren<VillagePortal>(true))
            {
                var from = VillageMap.Cell(map.transform.InverseTransformPoint(p.transform.position));
                var to = p.destinationCell;
                var d = p.direction;
                if (map.IsBlocked(from) || Mathf.Abs(d.x)+Mathf.Abs(d.y) != 1)
                    throw new InvalidDataException($"출입구 위치 또는 방향을 확인하세요. {from}");
                char dir = d.x == 1 ? 'R' : d.x == -1 ? 'L' : d.y == 1 ? 'U' : 'D';
                text.AppendLine($"{from.x} {from.y} {dir} {p.destinationMap} {to.x} {to.y}");
            }
            return text.ToString();
        }
    }
}
