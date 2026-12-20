# 게임 리소스

[맵 목록과 시작 위치](Data/Maps.txt) · [포털 연결](Data/Portals.txt) · [맵 편집기 사용법](Data/MapEdit.md)

## 장소별 파일

예를 들어 주인공 집의 가구를 바꾸려면 **그림**에서 시트를, **배치표**에서 위치를, **충돌**에서 걸을 수 있는 칸을 확인합니다. 세 폴더 모두 `Maps.txt`의 해당 `map` 행 마지막에 적힌 장소명을 사용합니다.

| 맵 ID | 장소 | 그림과 시트 | 배치표 | 충돌 |
|---|---|---|---|---|
| 1 | 마을 | [Main01](Sprite/Map/Main01/) | [배치표](Data/Placements/Main01/) | [충돌](Tilemap/Main01/) |
| 2 | 숲 | [Main02](Sprite/Map/Main02/) | [배치표](Data/Placements/Main02/) | [충돌](Tilemap/Main02/) |
| 3 | 느티마을 | [Neuti95](Sprite/Map/Neuti95/) | [배치표](Data/Placements/Neuti95/) | [충돌](Tilemap/Neuti95/) |
| 4 | 주인공 집 | [HeroHome](Sprite/Map/HeroHome/) | [배치표](Data/Placements/HeroHome/) | [충돌](Tilemap/HeroHome/) |
| 5·6 | 느티국민학교 1·2층 | [School](Sprite/Map/School/) | [배치표](Data/Placements/School/) | [충돌](Tilemap/School/) |
| 7 | 은하슈퍼 | [Market](Sprite/Map/Market/) | [배치표](Data/Placements/Market/) | [충돌](Tilemap/Market/) |
| 8 | 오락실 | [Arcade](Sprite/Map/Arcade/) | [배치표](Data/Placements/Arcade/) | [충돌](Tilemap/Arcade/) |
| 9 | 북쪽 숲길 | [NorthForest](Sprite/Map/NorthForest/) | [배치표](Data/Placements/NorthForest/) | [충돌](Tilemap/NorthForest/) |
| 10 | 문방구 | [Stationery](Sprite/Map/Stationery/) | [배치표](Data/Placements/Stationery/) | [충돌](Tilemap/Stationery/) |
| 11 | 이발관 | [Barber](Sprite/Map/Barber/) | [배치표](Data/Placements/Barber/) | [충돌](Tilemap/Barber/) |
| 12~20 | 이웃집 9채 | [Neighbors](Sprite/Map/Neighbors/) | [배치표](Data/Placements/Neighbors/) | [충돌](Tilemap/Neighbors/) |

[공용 타일과 나무](Sprite/Map/Common/)는 여러 장소에서 함께 씁니다. 주민의 시작 위치는 해당 맵의 배치표 또는 `Maps.txt`의 `resident` 행에서 찾을 수 있습니다.

## 인물과 화면

| 분류 | 바로가기 |
|---|---|
| 플레이어 | [하리와 장비 외형](Sprite/Player/Hari/) · [로웬](Sprite/Player/Lowen/) · [장훈](Sprite/Player/Janghoon/) · [기본 캐릭터](Sprite/Player/Default/) |
| 주민 | [느티마을과 은하슈퍼](Sprite/NPC/Neuti95/) · [학교](Sprite/NPC/School/) · [이웃집과 가게](Sprite/NPC/Neighbors/) · [오락실](Sprite/NPC/Arcade/) · [기타 NPC](Sprite/NPC/) |
| 건물과 몬스터 | [포션 상점](Sprite/Building/PotionShop/) · [닭](Sprite/Monster/Chicken/) |
| 아이템과 효과 | [무기](Sprite/Item/Weapons/) · [방어구](Sprite/Item/Armor/) · [소지품 아이콘](Sprite/Item/Inventory/) · [공격](Sprite/Effect/Attack/) · [타격](Sprite/Effect/Hit/) |
| 기본 화면 | [메뉴](Sprite/UI/Menu/) · [체력·마나·미니맵](Sprite/UI/HUD/) · [대화](Sprite/UI/Dialogue/) |
| 창과 미니게임 | [소지품](Sprite/UI/Inventory/) · [장비](Sprite/UI/Equipment/) · [스킬](Sprite/UI/Skills/) · [상점](Sprite/UI/Shop/) · [오락실](Sprite/UI/Arcade/) |
| 소리와 영상 | [배경음악](Sound/Music/) · [전투](Sound/Combat/) · [오락실](Sound/Arcade/) · [영상](Media/) |

## 추가 및 보관

- [Sprite/](Sprite/)에는 `.aseprite`, `.png`, `.bmp`만 둡니다. [변환 방법](../Tools/README.md)을 따라 필요한 그림만 해당 폴더로 내보냅니다.
- 배치표와 충돌 지도는 클라이언트와 서버가 함께 사용합니다. 새 맵을 추가하면 두 곳의 파일과 설정을 함께 갱신합니다.
- [참고 이미지](Reference/)와 이전 [맵 그림](Sprite/Map/Legacy/), [충돌 지도](Tilemap/Archive/), [맵 데이터](Data/Legacy/), [영상](Media/Archive/)은 별도로 보관합니다.
