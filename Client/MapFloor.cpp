#include "pch.h"
#include "MapFloor.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include <algorithm>
#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")

namespace
{
	constexpr int Cell = VillageMap::CellSize;
}

MapFloor::MapFloor(VillageMap::Id map, Sprite& source, VillageMap::FloorTiles saved,
	const VillageMap::FloorTiles* draft)
	: _map(map), _source(source), _saved(std::move(saved)), _tiles(draft ? *draft : _saved)
{
	SetLayer(LAYER_BACKGROUND);
}

bool MapFloor::ReadLayer(const std::wstring& path, Vec2Int size, std::vector<DWORD>& pixels)
{
	using Microsoft::WRL::ComPtr;
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICBitmapDecoder> decoder;
	ComPtr<IWICBitmapFrameDecode> frame;
	ComPtr<IWICFormatConverter> converter;
	UINT width = 0, height = 0;
	if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
		FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
		FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
		width != UINT(size.x) || height != UINT(size.y) || FAILED(factory->CreateFormatConverter(&converter)) ||
		FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
			nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
	pixels.resize(size_t(width) * height);
	return SUCCEEDED(converter->CopyPixels(nullptr, width * 4, UINT(pixels.size() * 4), reinterpret_cast<BYTE*>(pixels.data())));
}

const std::vector<DWORD>& MapFloor::CleanTerrain()
{
	if (!_checked)
	{
		_checked = true;
		if (_map == VillageMap::Neuti95Id || _map == VillageMap::NorthForestId)
		{
			const auto path = VillageMap::ResourceRoot() + VillageMap::Map(_map).SpritePath(L"terrain_base.png");
			if (!ReadLayer(path, _source.GetSize(), _base))
			{
				_base.clear();
				::OutputDebugStringW(L"Unable to load clean terrain, using original map background.\n");
			}
		}
	}
	return _base;
}

void MapFloor::DrawTile(HDC dc, int x, int y, int source)
{
	const int w = VillageMap::Columns(_map);
	const int sx = source % w * Cell, sy = source / w * Cell;
	const auto& base = CleanTerrain();
	if (!base.empty())
	{
		// Upload only the requested cell, not an entire 3200px bitmap for each blit.
		DWORD tile[Cell * Cell];
		for (int row = 0; row < Cell; ++row)
			std::copy_n(base.data() + (sy + row) * w * Cell + sx, Cell, tile + row * Cell);
		BITMAPINFO info{};
		info.bmiHeader = { sizeof(BITMAPINFOHEADER), Cell, -Cell, 1, 32, BI_RGB };
		::SetDIBitsToDevice(dc, x, y, Cell, Cell, 0, 0, 0, Cell, tile, &info, DIB_RGB_COLORS);
	}
	else if (VillageMap::IsInterior(_map))
		::AlphaBlend(dc, x, y, Cell, Cell, _source.GetDC(), sx, sy, Cell, Cell, { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
	else
		::BitBlt(dc, x, y, Cell, Cell, _source.GetDC(), sx, sy, SRCCOPY);
}

void MapFloor::Render(HDC dc)
{
	if (!_tiles.empty()) DrawVisible(dc, false);
}

// Hold Space to show exactly what the eyedropper can sample under buildings and shadows.
void MapFloor::DrawVisible(HDC dc, bool includeBase)
{
	RECT clip;
	if (::GetClipBox(dc, &clip) <= NULLREGION) return;
	const auto camera = GET(SceneMgr)->GetCameraPos();
	const int left = int(_pos.x) - int(camera.x) + GWinSizeX / 2;
	const int top = int(_pos.y) - int(camera.y) + GWinSizeY / 2;
	const int w = VillageMap::Columns(_map);
	const int firstX = (std::max)(0, (int(clip.left) - left) / Cell);
	const int firstY = (std::max)(0, (int(clip.top) - top) / Cell);
	const int endX = (std::min)(w, (int(clip.right) - left + Cell - 1) / Cell);
	const int endY = (std::min)(VillageMap::Rows(_map), (int(clip.bottom) - top + Cell - 1) / Cell);
	for (int y = firstY; y < endY; ++y)
	{
		auto it = _tiles.lower_bound(y * w + firstX);
		const int end = y * w + endX;
		if (!includeBase)
		{
			for (; it != _tiles.end() && it->first < end; ++it)
				DrawTile(dc, left + it->first % w * Cell, top + y * Cell, it->second);
			continue;
		}
		for (int i = y * w + firstX; i < end; ++i)
		{
			const bool edited = it != _tiles.end() && it->first == i;
			DrawTile(dc, left + i % w * Cell, top + y * Cell, edited ? it->second : i);
			if (edited) ++it;
		}
	}
}
