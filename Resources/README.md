# 게임 리소스

[맵 목록과 시작 위치](Data/Maps.txt) · [포털 연결](Data/Portals.txt) · [맵 편집기 사용법](Data/MapEdit.md)

## 낮과 밤

[야간 조명 시트](Sprite/Map/Lighting/)는 건물과 소품의 원래 시트 좌표를 사용합니다. [광원 목록](Data/Lighting/)의 각 줄은 시트 안의 X, Y, 빛의 반경이며 단위는 픽셀입니다. 맵에서 건물과 전봇대를 옮기면 불빛도 따라갑니다. 맵 편집기는 낮의 원래 색을 유지합니다.

옥탑방은 [장판 그림](Sprite/Map/HillVillage/Hill_RoofRoom_shade.png)으로 햇빛을 가리고, [창문 가림 지도](Sprite/Map/HillVillage/Hill_RoofRoom_depth.png)로 창밖과 실내를 구분합니다. [시간대별 동작](../doc/기획/03_게임플레이.md#마을의-하루)을 참고하세요.

## 장소별 파일

예를 들어 하리의 옥탑방에 놓인 가구를 바꾸려면 **그림**에서 시트를, **배치표**에서 위치를, **충돌**에서 걸을 수 있는 칸을 확인합니다. 배경, 배치표, 충돌 파일은 `Maps.txt`의 `map` 행에 적힌 장소별 폴더에 있습니다.

새 캐릭터는 **절벽마을 라디오집 옥상(37)**의 파란 문 앞 (17, 8)에서 시작합니다. W로 하리의 옥탑방(38)에 들어가고 현관에서 S로 나옵니다. 오른쪽 난간이 열린 (20, 8)에서 D로 바깥 계단에 나가 S로 내려가면 절벽마을(1) 골목입니다. 강을 건너 남서쪽 길로 나가면 숲(2)으로 이어집니다. 숲을 가로질러 서쪽으로 나가면 느티나무 마을(3)의 정류장이 나옵니다.

| 맵 ID | 장소 | 그림과 시트 | 배치표 | 충돌 |
|---|---|---|---|---|
| 1 | 절벽마을 | [Main01](Sprite/Map/Main01/) | [배치표](Data/Placements/Main01/) | [충돌](Tilemap/Main01/) |
| 2 | 숲 | [Main02](Sprite/Map/Main02/) | [배치표](Data/Placements/Main02/) | [충돌](Tilemap/Main02/) |
| 3 | 느티나무 마을 | [Neuti95](Sprite/Map/Neuti95/) | [배치표](Data/Placements/Neuti95/) | [충돌](Tilemap/Neuti95/) |
| 4 | 푸른 지붕집 | [HeroHome](Sprite/Map/HeroHome/) | [배치표](Data/Placements/HeroHome/) | [충돌](Tilemap/HeroHome/) |
| 5·6 | 느티국민학교 1·2층 | [School](Sprite/Map/School/) | [배치표](Data/Placements/School/) | [충돌](Tilemap/School/) |
| 7 | 은하슈퍼 | [Market](Sprite/Map/Market/) | [배치표](Data/Placements/Market/) | [충돌](Tilemap/Market/) |
| 8 | 오락실 | [Arcade](Sprite/Map/Arcade/) | [배치표](Data/Placements/Arcade/) | [충돌](Tilemap/Arcade/) |
| 9 | 북쪽 숲길 | [NorthForest](Sprite/Map/NorthForest/) | [배치표](Data/Placements/NorthForest/) | [충돌](Tilemap/NorthForest/) |
| 10 | 문방구 | [Stationery](Sprite/Map/Stationery/) | [배치표](Data/Placements/Stationery/) | [충돌](Tilemap/Stationery/) |
| 11 | 이발관 | [Barber](Sprite/Map/Barber/) | [배치표](Data/Placements/Barber/) | [충돌](Tilemap/Barber/) |
| 12~20 | 이웃집 9채 | [Neighbors](Sprite/Map/Neighbors/) | [배치표](Data/Placements/Neighbors/) | [충돌](Tilemap/Neighbors/) |
| 21~37 | 절벽마을 이웃집 11채와 옥상, 상점 4곳 | [HillVillage](Sprite/Map/HillVillage/) | [배치표](Data/Placements/HillVillage/) | [충돌](Tilemap/HillVillage/) |
| 38 | 하리의 옥탑방 | [HillVillage](Sprite/Map/HillVillage/) · [침대와 문](Sprite/Map/HeroHome/) | [배치표](Data/Placements/HillVillage/) | [충돌](Tilemap/HillVillage/) |

[공용 타일](Sprite/Map/Common/Tile.bmp)은 구형 충돌 표시용으로 보관합니다. 현재 P키 그리드는 클라이언트가 직접 그립니다. 절벽마을과 숲은 [느티나무 마을](Sprite/Map/Neuti95/)의 시트를 공유합니다. 절벽마을의 벽돌 담장, 열린 철대문, 수도, 화분, 음료수 상자, 전선, 난간, 수국, 표지판은 [전용 시트](Sprite/Map/Main01/main01_garden.bmp)에 있습니다. 숲은 [북쪽 숲길](Sprite/Map/NorthForest/)의 시트도 사용합니다. 공유 시트 위치는 `layer atlas` 행의 네 번째 항목에서 확인합니다. 주민의 시작 위치는 해당 맵의 배치표 또는 `Maps.txt`의 `resident` 및 `patrol` 행에서 찾을 수 있습니다.

## 인물과 화면

| 분류 | 바로가기 |
|---|---|
| 플레이어 | [하리의 동작과 장비 외형](Sprite/Player/Hari/) · [상의와 하의](Sprite/Player/Hari/hari_seasons_a.bmp) · [의류 아이콘](Sprite/UI/Equipment/ui_clothes_a.bmp) |
| 주민 | [절벽마을 주민](Sprite/NPC/Main01/) · [절벽마을 실내 주민과 점주](Sprite/NPC/HillVillage/) · [느티나무 마을 주민과 상점 주인](Sprite/NPC/Neuti95/) · [학교](Sprite/NPC/School/) · [이웃집과 가게](Sprite/NPC/Neighbors/) · [오락실](Sprite/NPC/Arcade/) |
| 두 마을 주민의 우산과 잠자리 | [우산](Sprite/NPC/Neuti95/town_umbrellas.bmp) · [이불과 잠든 주민](Sprite/NPC/Neuti95/town_sleepers.bmp) · [주민의 일과](../doc/기획/03_게임플레이.md#주민의-귀가와-아침-산책) |
| 사계절 | [야외·창문](Sprite/Map/Seasons/) · [주민 외출복](Sprite/NPC/Neuti95/town_outfits.bmp) · [계절과 날씨](../doc/기획/03_게임플레이.md#마을의-사계절) |
| 몬스터 | [닭](Sprite/Monster/Chicken/) |
| 아이템과 효과 | [화살](Sprite/Item/Weapons/Arrow.bmp) · [물약과 소지품 칸](Sprite/UI/Inventory/ui_items_a.bmp) · [타격](Sprite/Effect/Hit/) |
| 기본 화면 | [메뉴](Sprite/UI/Menu/) · [체력·마나·미니맵](Sprite/UI/HUD/) · [대화](Sprite/UI/Dialogue/) |
| 창과 미니게임 | [소지품](Sprite/UI/Inventory/) · [장비](Sprite/UI/Equipment/) · [스킬](Sprite/UI/Skills/) · [상점](Sprite/UI/Shop/) · [오락실](Sprite/UI/Arcade/) |
| 소리와 영상 | [오락실 효과음](Sound/Arcade/) · [인트로 영상](Media/intro.wmv) |

## 추가 및 보관

- Aseprite 원본과 PNG는 아트 저장소의 `rpg/`에서 관리합니다. [변환 방법](../Tools/README.md)에 따라 게임과 편집기가 읽는 BMP만 [Sprite/](Sprite/)로 내보냅니다.
- 배치표와 충돌 지도는 클라이언트와 서버가 함께 사용합니다. 새 맵을 추가하면 두 곳의 파일과 설정을 함께 갱신합니다.
- 제외한 파일은 아트 저장소의 `Archive/TheLegendOfBeak/ResourceIndex.csv`에서 원래 경로로 검색합니다. `ArtPath` 열에 현재 원본 또는 보관본의 위치가 있습니다.
