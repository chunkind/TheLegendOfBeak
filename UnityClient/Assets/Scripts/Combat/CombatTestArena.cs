#if UNITY_EDITOR
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.InputSystem;

namespace Beak.World
{
    // 숲과 플레이어가 Awake에서 원래 마을과 저장 기록을 연결하기 전에 연습용 설정을 주입한다.
    [DefaultExecutionOrder(-500)]
    public sealed class CombatTestArena : MonoBehaviour
    {
        [SerializeField] VillagePlayer player;
        [SerializeField, Range(4, 40)] int monsterCount = 24;
        [SerializeField, Range(50, 500)] int monsterHP = 150;
        [SerializeField, Range(1f, 8f)] float respawnSeconds = 2.5f;

        ForestCombat forest;
        Vector2Int center;
        readonly List<Vector2Int> nearby = new();

        void Awake()
        {
            player.PreparePractice();
            var map = player.map;
            center = VillageMap.Cell(player.transform.position - map.transform.position);
            forest = map.GetComponent<ForestCombat>();
            forest.count = monsterCount;
            // 길찾기 초기화가 입구 오브젝트를 사용하므로 실제 문은 두고 맵 간 이동만 끊는다.
            map.westVillagePrefab = null;
            map.passages = System.Array.Empty<VillagePortal>();
        }

        void Start()
        {
            player.attack.PracticeStrike += ShowStrike;
            ResetWave();
        }

        void OnDestroy()
        {
            if (player) player.attack.PracticeStrike -= ShowStrike;
        }

        // 같은 주먹 시트를 사용해도 입력 예약과 실제 오른손 타격을 구분할 수 있게 한다.
        void ShowStrike(Skill skill, bool right)
        {
            string left = skill == Skill.Basic ? "잽" : SkillInfo.For(skill).Name;
            string second = skill == Skill.Basic ? "스트레이트" : left;
            player.PracticeNotice(right ? $"왼손 {left} → 오른손 {second}" : $"왼손 {left}");
        }

        void ResetWave()
        {
            player.Inventory.ResetPracticeVitals();
            CollectSpawns(center);
            int index = 0;
            foreach (var bird in forest.Chickens)
            {
                // 시작하자마자 방향을 돌리지 않고도 한 마리에게 잽을 맞힐 수 있게 한다.
                if (index++ == 0) bird.Spawn(center + Vector2Int.up, monsterHP);
                else Place(bird);
            }
            player.DebugTeleport(player.map, center);
            player.PracticeNotice("전투 연습   R 재배치 · G 무기 · H 회복 · V 무적");
        }

        void CollectSpawns(Vector2Int origin)
        {
            nearby.Clear();
            var paths = forest.Paths;
            paths.Follow(origin);
            foreach (var cell in paths.Spawns)
            {
                // 벽 건너편이거나 추격 범위 밖인 칸, 플레이어의 바로 옆 칸은 제외한다.
                int cost = paths.Cost(cell);
                if (cost >= 3 && cost < ForestPaths.Sight && (cell - origin).sqrMagnitude >= 9)
                    nearby.Add(cell);
            }
        }

        void Place(ForestChicken bird)
        {
            if (nearby.Count == 0) return;
            int start = Random.Range(0, nearby.Count);
            for (int spacing = 2; spacing >= 1; spacing--)
            for (int i = 0; i < nearby.Count; i++)
            {
                var cell = nearby[(start + i) % nearby.Count];
                if (forest.Reserved(cell, bird, spacing)) continue;
                bird.Spawn(cell, monsterHP);
                return;
            }
        }

        void Update()
        {
            var keys = Keyboard.current;
            var bag = player.Inventory;
            if (bag.HP <= 0 || keys?.rKey.wasPressedThisFrame == true)
            {
                ResetWave();
                return;
            }
            if (keys?.hKey.wasPressedThisFrame == true)
            {
                bag.RecoverAtBed(int.MaxValue);
                player.PracticeNotice("HP · MP 회복");
            }
            if (keys?.vKey.wasPressedThisFrame == true)
            {
                bag.DebugInvincible = !bag.DebugInvincible;
                player.PracticeNotice(bag.DebugInvincible ? "무적 켜짐" : "무적 꺼짐");
            }
            if (keys?.gKey.wasPressedThisFrame == true && !player.Attacking && !player.Swaying)
            {
                // 장갑을 다시 선택하면 벗겨지는 본편 장비 규칙을 그대로 사용한다.
                var gear = bag.Equipment.Weapon == PlayerWeapon.Unarmed ? Gear.Bow : Gear.Gloves;
                if (bag.TryToggleGear(gear))
                    player.PracticeNotice(bag.Equipment.Weapon == PlayerWeapon.Unarmed ? "맨손" : GearInfo.For(gear).Name);
            }

            if (player.InSafeZone) return;
            bool collected = false;
            foreach (var bird in forest.Chickens)
            {
                if (bird.Alive || Time.timeAsDouble - bird.DefeatedAt < respawnSeconds) continue;
                if (!collected)
                {
                    CollectSpawns(player.CurrentCell);
                    collected = true;
                }
                Place(bird);
            }
        }
    }
}
#endif
