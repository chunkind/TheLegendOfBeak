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

[공용 타일](Sprite/Map/Common/Tile.bmp)은 구형 충돌 표시용으로 보관합니다. 현재 P키 그리드는 클라이언트가 직접 그립니다. 나무와 건물은 장소별 시트에서 찾습니다. 주민의 시작 위치는 해당 맵의 배치표 또는 `Maps.txt`의 `resident` 행에서 찾을 수 있습니다.

## 인물과 화면

| 분류 | 바로가기 |
|---|---|
| 플레이어 | [하리의 동작과 장비 외형](Sprite/Player/Hari/) |
| 주민 | [느티마을과 은하슈퍼](Sprite/NPC/Neuti95/) · [학교](Sprite/NPC/School/) · [이웃집과 가게](Sprite/NPC/Neighbors/) · [오락실](Sprite/NPC/Arcade/) · [기존 마을 상인](Sprite/NPC/Jungha/) |
| 몬스터 | [닭](Sprite/Monster/Chicken/) |
| 아이템과 효과 | [화살](Sprite/Item/Weapons/Arrow.bmp) · [물약과 소지품 칸](Sprite/UI/Inventory/ui_items_a.bmp) · [타격](Sprite/Effect/Hit/) |
| 기본 화면 | [메뉴](Sprite/UI/Menu/) · [체력·마나·미니맵](Sprite/UI/HUD/) · [대화](Sprite/UI/Dialogue/) |
| 창과 미니게임 | [소지품](Sprite/UI/Inventory/) · [장비](Sprite/UI/Equipment/) · [스킬](Sprite/UI/Skills/) · [상점](Sprite/UI/Shop/) · [오락실](Sprite/UI/Arcade/) |
| 소리와 영상 | [오락실 효과음](Sound/Arcade/) · [인트로 영상](Media/intro.wmv) |

## 추가 및 보관

- Aseprite 원본과 PNG는 아트 저장소의 `rpg/`에서 관리합니다. [변환 방법](../Tools/README.md)에 따라 게임과 편집기가 읽는 BMP만 [Sprite/](Sprite/)로 내보냅니다.
- 배치표와 충돌 지도는 클라이언트와 서버가 함께 사용합니다. 새 맵을 추가하면 두 곳의 파일과 설정을 함께 갱신합니다.
- 제외한 파일은 아트 저장소의 `Archive/TheLegendOfBeak/ResourceIndex.csv`에서 원래 경로로 검색합니다. `ArtPath` 열에 현재 원본 또는 보관본의 위치가 있습니다.
