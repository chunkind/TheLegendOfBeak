using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed class VillageCharacterInfo : MonoBehaviour
    {
        [System.Serializable]
        public class Meter
        {
            public Text value;
            public RectTransform fill;

            public void Show(int current, int maximum, bool available)
            {
                value.text = available ? $"{current} / {maximum}" : "—";
                // 폭을 원본 픽셀 단위로 맞추고, 0이 아닌 양은 최소 한 픽셀로 구별한다.
                float width = ((RectTransform)fill.parent).rect.width;
                float pixels = available && current > 0 ? Mathf.Max(1, Mathf.Floor(width * current / maximum)) : 0;
                fill.SetSizeWithCurrentAnchors(RectTransform.Axis.Horizontal, pixels);
            }
        }

        public Text characterName, level, remaining;
        public Meter hp, mp, experience;
        public Text attack, defence, style, speed, money, location;
        public VillageInventory.Cell[] worn;

        float lastSpeed;
        VillageMap lastMap;

        internal void Refresh(VillagePlayer player)
        {
            var bag = player.Inventory;
            bool ready = bag.Available;
            characterName.text = player.characterName;
            level.text = ready ? $"Lv.{bag.Level}" : "Lv.—";
            hp.Show(bag.HP, bag.MaxHP, ready);
            mp.Show(bag.MP, bag.MaxMP, ready);
            experience.Show(bag.LevelExperience, PlayerInventory.ExperiencePerLevel, ready);
            remaining.text = ready ? $"다음 레벨까지  {PlayerInventory.ExperiencePerLevel - bag.LevelExperience} EXP"
                : "저장 기록을 확인해 주세요.";
            attack.text = ready ? bag.Attack.ToString() : "—";
            defence.text = ready ? bag.Equipment.Defence.ToString() : "—";
            style.text = !ready ? "—" : bag.Equipment.weapon switch
            {
                Gear.Bow => "활",
                Gear.Gloves => "권투 장갑",
                _ => "주먹"
            };
            money.text = ready ? $"{bag.Money:N0}원" : "—";

            lastSpeed = player.speed;
            lastMap = player.map;
            speed.text = $"{lastSpeed / VillageMap.PixelsPerCell:F2}칸/초";
            location.text = lastMap.mapId switch
            {
                VillageMap.Street => "절벽마을",
                VillageMap.Forest => "숲",
                VillageMap.NeutiVillage => "느티나무 마을",
                VillageMap.Rooftop => "라디오집 옥상",
                VillageMap.RoofRoom => "옥탑방",
                _ => string.IsNullOrEmpty(lastMap.displayName) ? "—" : lastMap.displayName
            };
        }

        // 이동 속도와 맵은 소지품 저장 없이도 달라진다.
        internal bool Changed(VillagePlayer player) =>
            lastSpeed != player.speed || lastMap != player.map || characterName.text != player.characterName;
    }
}
