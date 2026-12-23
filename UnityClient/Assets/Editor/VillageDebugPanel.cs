using System;
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace Beak.World.Editor
{
    public sealed class VillageDebugPanel : EditorWindow
    {
        static readonly int[] Speeds = { 1, 2, 5, 10 };
        static readonly string[] SpeedLabels = { "1배", "2배", "5배", "10배" };
        static readonly string[] Seasons = { "자동", "봄", "여름", "가을", "겨울" };
        static readonly string[] Weathers = { "자동", "맑음", "비", "폭우", "눈" };
        static readonly int[] Hours = { 6, 12, 18, 20, 23 };
        static readonly string[] Times = { "06시", "12시", "18시", "20시", "23시" };
        VillagePlayer player;
        VillageMap[] maps;
        string[] names;
        int index;
        Vector2Int cell;
        Vector2 scroll;
        string result;

        [MenuItem("Tools/Cliff Village/Debug Panel", false, 20)]
        public static void Open()
        {
            var panel = GetWindow<VillageDebugPanel>("마을 디버그");
            panel.minSize = new Vector2(310, 290);
            panel.Show();
        }

        void OnEnable() => EditorApplication.playModeStateChanged += PlayChanged;
        void OnDisable() => EditorApplication.playModeStateChanged -= PlayChanged;
        void PlayChanged(PlayModeStateChange state)
        {
            player = null;
            maps = null;
            result = null;
            Repaint();
        }

        void OnInspectorUpdate() => Repaint();

        static string NameOf(VillageMap area) => area.mapId switch
        {
            VillageMap.Street => "절벽마을", VillageMap.Forest => "숲",
            VillageMap.NeutiVillage => "느티나무 마을", VillageMap.Rooftop => "라디오집 옥상",
            VillageMap.RoofRoom => "하리의 옥탑방", _ => area.displayName
        };

        void ReadMaps()
        {
            var list = new List<VillageMap>(FindObjectsByType<VillageMap>(FindObjectsInactive.Include, FindObjectsSortMode.None));
            var forest = list.Find(m => m.mapId == VillageMap.Forest);
            if (forest && forest.westVillagePrefab && !list.Exists(m => m.mapId == VillageMap.NeutiVillage))
                list.AddRange(forest.westVillagePrefab.GetComponentsInChildren<VillageMap>(true));
            maps = list.OrderBy(m => m.mapId).ToArray();
            names = maps.Select(m => $"{m.mapId:00}   {NameOf(m)}").ToArray();
            UseCurrent();
        }

        void UseCurrent()
        {
            index = Mathf.Max(0, Array.IndexOf(maps, player.map));
            cell = player.CurrentCell;
        }

        static Vector2Int Entrance(VillageMap area)
        {
            switch (area.mapId)
            {
                case VillageMap.Street: return new Vector2Int(43, 34);
                case VillageMap.Forest: return new Vector2Int(96, 89);
                case VillageMap.NeutiVillage: return new Vector2Int(43, 60);
                case VillageMap.Rooftop: return new Vector2Int(17, 9);
                case VillageMap.RoofRoom: return new Vector2Int(4, 8);
            }
            foreach (var p in area.passages)
                if (p.direction == Vector2Int.down)
                    return VillageMap.Cell(p.transform.localPosition) + Vector2Int.down;
            return area.size / 2;
        }

        void Jump()
        {
            if (!player.DebugTeleport(maps[index], cell))
            {
                result = "위치 또는 이동 상태를 확인하세요.";
                return;
            }
            bool moved = player.CurrentCell != cell;
            ReadMaps();
            result = moved ? $"가까운 빈 칸 {cell}로 이동했어요." : $"{NameOf(player.map)} {cell}로 이동했어요.";
            GUI.FocusControl(null);
        }

        void Shortcut(string text, int id)
        {
            if (!GUILayout.Button(text, GUILayout.Height(24))) return;
            int found = Array.FindIndex(maps, m => m.mapId == id);
            if (found < 0) { result = "씬에 해당 맵이 없어요."; return; }
            index = found;
            cell = Entrance(maps[index]);
            Jump();
        }

        void OnGUI()
        {
            GUILayout.Space(6);
            if (EditorApplication.isPlaying && (!player || maps == null))
            {
                player = FindFirstObjectByType<VillagePlayer>();
                if (player) ReadMaps();
            }
            if (!EditorApplication.isPlaying || !player || !player.DebugCamera || player.Inventory == null)
            {
                EditorGUILayout.HelpBox("CliffVillage 씬에서 ▶ 재생을 누르면 사용할 수 있어요.", MessageType.Info);
                return;
            }
            var camera = player.DebugCamera;
            int minute = Mathf.FloorToInt(camera.Hour * 60);
            scroll = EditorGUILayout.BeginScrollView(scroll);
            using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
            {
                EditorGUILayout.LabelField($"{NameOf(player.map)}    {player.CurrentCell}    {minute/60:00}:{minute%60:00}", EditorStyles.boldLabel);
                EditorGUILayout.LabelField($"HP {player.Inventory.HP}/{player.Inventory.MaxHP}      MP {player.Inventory.MP}/{player.Inventory.MaxMP}      {player.speed * player.DebugSpeed:0} px/s");
            }
            using (new EditorGUI.DisabledScope(!player.DebugReady))
            {
                using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
                {
                    EditorGUILayout.LabelField("순간이동", EditorStyles.boldLabel);
                    using (new EditorGUILayout.HorizontalScope())
                    {
                        Shortcut("절벽마을", 1);
                        Shortcut("숲", 2);
                        Shortcut("느티나무", 3);
                        Shortcut("옥상", 37);
                        Shortcut("옥탑방", 38);
                    }
                    int next = EditorGUILayout.Popup(index, names);
                    if (index != next)
                    {
                        index = next;
                        cell = Entrance(maps[index]);
                        result = null;
                        GUI.FocusControl(null);
                    }
                    var size = maps[index].size;
                    EditorGUILayout.LabelField($"왼쪽 위 기준    X 0~{size.x-1}     Y 0~{size.y-1}", EditorStyles.miniLabel);
                    cell = EditorGUILayout.Vector2IntField(GUIContent.none, cell);
                    using (new EditorGUILayout.HorizontalScope())
                    {
                        if (GUILayout.Button("현재 좌표", GUILayout.Height(24))) { UseCurrent(); GUI.FocusControl(null); }
                        if (GUILayout.Button("기본 위치", GUILayout.Height(24))) { cell = Entrance(maps[index]); GUI.FocusControl(null); }
                        using (new EditorGUI.DisabledScope((uint)cell.x >= size.x || (uint)cell.y >= size.y))
                            if (GUILayout.Button("이동", GUILayout.Height(24))) Jump();
                    }
                    if (!string.IsNullOrEmpty(result)) EditorGUILayout.LabelField(result, EditorStyles.miniLabel);
                }
                using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
                {
                    EditorGUILayout.LabelField("캐릭터 이동 속도", EditorStyles.boldLabel);
                    int speed = GUILayout.Toolbar(Array.IndexOf(Speeds, player.DebugSpeed), SpeedLabels, GUILayout.Height(23));
                    if (speed >= 0) player.DebugSpeed = Speeds[speed];
                    using (new EditorGUILayout.HorizontalScope())
                    {
                        player.DebugCollision(GUILayout.Toggle(player.DebugNoClip, "충돌 무시", "Button", GUILayout.Height(24)));
                        player.Inventory.DebugInvincible = GUILayout.Toggle(player.Inventory.DebugInvincible, "무적", "Button", GUILayout.Height(24));
                    }
                }
                using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
                {
                    EditorGUILayout.LabelField("시간과 날씨 미리보기", EditorStyles.boldLabel);
                    bool manual = GUILayout.Toggle(camera.previewTime, "시각 고정");
                    if (manual && !camera.previewTime) camera.previewHour = camera.Hour;
                    camera.previewTime = manual;
                    int fixedHour = GUILayout.Toolbar(-1, Times, GUILayout.Height(22));
                    if (fixedHour >= 0) { camera.previewTime = true; camera.previewHour = Hours[fixedHour]; }
                    int at = camera.previewTime ? Mathf.RoundToInt(camera.previewHour*60) : minute;
                    EditorGUI.BeginChangeCheck();
                    using (new EditorGUILayout.HorizontalScope())
                    {
                        int time = Mathf.RoundToInt(GUILayout.HorizontalSlider(at, 0, 1439));
                        GUILayout.Label($"{time/60:00}:{time%60:00}", GUILayout.Width(48));
                        if (EditorGUI.EndChangeCheck()) { camera.previewTime = true; camera.previewHour = (time + .001f) / 60f; }
                    }
                    EditorGUILayout.LabelField("계절", EditorStyles.miniBoldLabel);
                    int season = GUILayout.Toolbar(camera.previewSeason ? 1+(int)camera.season : 0, Seasons, GUILayout.Height(22));
                    camera.previewSeason = season > 0;
                    if (season > 0) camera.season = (Season)(season-1);
                    EditorGUILayout.LabelField("날씨", EditorStyles.miniBoldLabel);
                    camera.previewWeather = (Weather)GUILayout.Toolbar((int)camera.previewWeather, Weathers, GUILayout.Height(22));
                }
                if (player.DebugOnline && GUILayout.Button("로컬 서버에 시각 · 날씨 적용"))
                    result = player.DebugServer(Mathf.Clamp(camera.previewTime ? Mathf.RoundToInt(camera.previewHour*60) : minute, 0, 1439),
                        camera.previewWeather, false) ? "월드에 변경을 요청했어요." : "로컬 서버 방장만 변경할 수 있어요.";
                if (GUILayout.Button("디버그 설정 초기화", GUILayout.Height(27)))
                {
                    player.DebugCollision(false);
                    player.DebugSpeed = 1;
                    player.Inventory.DebugInvincible = false;
                    camera.previewSeason = camera.previewTime = false;
                    camera.previewWeather = Weather.Auto;
                    if (player.DebugOnline) player.DebugServer(0, Weather.Auto, true);
                    result = null;
                    UseCurrent();
                }
            }
            if (!player.DebugReady) EditorGUILayout.HelpBox("이동, 수면 또는 부활이 끝나면 조작할 수 있어요.", MessageType.Info);
            EditorGUILayout.EndScrollView();
        }
    }
}
