#include "pch.h"
#include "MiniMap.h"
#include "GameScene.h"
#include "SceneMgr.h"
#include "Actor.h"
#include "SpriteActor.h"
#include "Tilemap.h"
#include "ResMgr.h"
#include "Core.h"
#include "MyPlayer.h"
#include "../Common/DayClock.h"
#include "../Common/Fishing.h"

MiniMap::MiniMap()
{
}

MiniMap::~MiniMap()
{
	if (_terrainDC != nullptr)
	{
		::SelectObject(_terrainDC, _prevBitmap);        // 원래 비트맵 되돌리고
		::DeleteObject(_terrainBitmap);                 // 내가 만든 비트맵 삭제
		::DeleteDC(_terrainDC);                         // 메모리 DC 삭제
	}
}

void MiniMap::BeginPlay()
{
	// 타일맵 가져오기
	_tm = GET(ResMgr)->GetTilemap(L"ActiveMap");
	if (_tm == nullptr)
		return;

	// BeginPlay가 두 번 불려도 한 번만 생성
	if (_terrainDC != nullptr)
		return;

	Vec2Int mapSize = _tm->GetMapSize();

	// 1. 화면 DC와 호환되는 메모리 DC + 비트맵 생성 (1셀 = 1px)
	HWND hwnd = GET(Core)->GetHwnd();
	HDC hdc = ::GetDC(hwnd);
	if (!hdc)
		return;
	_terrainDC = ::CreateCompatibleDC(hdc);
	if (_terrainDC)
		_terrainBitmap = ::CreateCompatibleBitmap(hdc, mapSize.x, mapSize.y);
	::ReleaseDC(hwnd, hdc);

	if (_terrainBitmap)
		_prevBitmap = (HBITMAP)::SelectObject(_terrainDC, _terrainBitmap);
	if (!_prevBitmap)
	{
		if (_terrainBitmap)
			::DeleteObject(_terrainBitmap);
		if (_terrainDC)
			::DeleteDC(_terrainDC);
		_terrainBitmap = nullptr;
		_terrainDC = nullptr;
		return;
	}
}

void MiniMap::RefreshTerrain(unsigned map, bool winter)
{
	if (!_terrainDC || !_tm)
		return;

	_terrainMap = map;
	_winter = winter;
	const auto& config = VillageMap::Map(map);
	const Vec2Int mapSize = _tm->GetMapSize();
	// 2. 메모리 DC에 타일 색칠
	for (int32 y = 0; y < mapSize.y; y++)
	{
		for (int32 x = 0; x < mapSize.x; x++)
		{
			Tile* tile = _tm->GetTileAt({ x, y });
			if (tile == nullptr)
				continue;

			if (winter && config.IsIce(x, y))
				::SetPixel(_terrainDC, x, y, RGB(145, 184, 209));
			else if (tile->value == 1)
				::SetPixel(_terrainDC, x, y, RGB(60, 55, 50));      // 진입 불가 칸
			else
				::SetPixel(_terrainDC, x, y, RGB(170, 160, 130));   // 이동 가능 칸
		}
	}
}

void MiniMap::Render(HDC hdc)
{
	// Skip building maps without changing the player's minimap preference.
	GameScene* curScene = GET(SceneMgr)->GetGameScene();
	if (!curScene || VillageMap::IsBuildingMap(curScene->GetMapId()))
		return;
	if (_sprite == nullptr || _tm == nullptr)
		return;

	// 32bit BMP(premultiplied alpha)의 알파 채널로 투명 처리 + 전체 반투명
	BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
	bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
	bf.BlendFlags = 0;                        // 예약된 값, 항상 0
	bf.SourceConstantAlpha = _alpha;          // 이미지 전체에 곱하는 투명도 (0~255)
	bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

	::SetStretchBltMode(hdc, COLORONCOLOR);

	::AlphaBlend(hdc,
		(int32)_pos.x - _size.x / 2,
		(int32)_pos.y - _size.y / 2,
		_size.x,
		_size.y,
		_sprite->GetDC(),
		_sprite->GetPos().x,
		_sprite->GetPos().y,
		_sprite->GetSize().x,
		_sprite->GetSize().y,
		bf);

	// Crop away the padding in the shared 100 x 100 grid. Use the same
	// centered projection for the terrain and every marker.
	const auto id = curScene->GetMapId();
	if (!id) return;
	const bool winter = DayClock::CurrentSeason() == Seasons::Season::Winter;
	if (_terrainMap != id || _winter != winter)
		RefreshTerrain(id, winter);
	const Vec2Int mapSize{ VillageMap::Columns(id), VillageMap::Rows(id) };
	const float scale = (std::min)(float(_scrinSize.x) / mapSize.x, float(_scrinSize.y) / mapSize.y);
	const int width = int(mapSize.x * scale + 0.5f), height = int(mapSize.y * scale + 0.5f);
	const int padX = (_scrinSize.x - width) / 2, padY = (_scrinSize.y - height) / 2;
	if (_terrainDC != nullptr)
	{
		const int left = int(_pos.x) - _scrinSize.x / 2, top = int(_pos.y) - _scrinSize.y / 2;
		if (padX || padY)
		{
			const RECT panel{ left, top, left + _scrinSize.x, top + _scrinSize.y };
			const auto previous = ::SetDCBrushColor(hdc, RGB(60, 55, 50));
			::FillRect(hdc, &panel, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
			::SetDCBrushColor(hdc, previous);
		}
		::StretchBlt(hdc, left + padX, top + padY, width, height,
			_terrainDC,
			0, 0,
			mapSize.x, mapSize.y,
			SRCCOPY);
	}


	MyPlayer* myPlayer = GET(SceneMgr)->GetMyPlayer();
	const int32 tileSize = _tm->GetTileSize();
	auto drawMarker = [&](Actor* obj, int32 size, COLORREF color)
	{
		const Vec2 pos = obj->GetPos();
		const float x = pos.x / tileSize;
		const float y = pos.y / tileSize;
		if (x < 0 || x >= mapSize.x || y < 0 || y >= mapSize.y)
			return;

		PrintDot(hdc, padX + int(x * scale), padY + int(y * scale), size, color);
	};

	for (Actor* obj : curScene->_actors[LAYER_OBJECT])
	{
		if (obj && obj != myPlayer && !dynamic_cast<SpriteActor*>(obj))
			drawMarker(obj, 4, RGB(80, 160, 255));
	}
	if (id == VillageMap::Neuti95Id)
	{
		// The foot of the striped float points to the tackle counter.
		const int x = int(_pos.x) - _scrinSize.x / 2 + padX + int((Fishing::ShopX + .5f) * scale);
		const int y = int(_pos.y) - _scrinSize.y / 2 + padY + int((Fishing::ShopY + .5f) * scale);
		constexpr COLORREF colors[]{ 0, RGB(38,31,41), RGB(237,101,80), RGB(255,240,191) };
		constexpr const char* pin[]{ "0011100", "0013100", "0122210", "1222221",
			"1222221", "1333331", "0133310", "0013100", "0001000" };
		for (int j = 0; j < int(std::size(pin)); ++j)
			for (int i = 0; i < 7; ++i)
				if (const int c = pin[j][i] - '0')
					::SetPixelV(hdc,x+i-3,y+j-8,colors[c]);
	}
	if (myPlayer)
		drawMarker(myPlayer, 6, RGB(255, 220, 0));
}

void MiniMap::SetSize(Vec2Int pos)
{
	Super::SetSize(pos);
	_scrinSize = { _size.x - 30, _size.y - 30 };
}

void MiniMap::PrintDot(HDC hdc, int32 x, int32 y, int32 size, COLORREF color)
{
	Utils::DrawDot(hdc, {
		_pos.x + x - _scrinSize.x / 2,
		_pos.y + y - _scrinSize.y / 2
	}, size, color);
}
