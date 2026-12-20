#include "pch.h"
#include "MapEditCanvas.h"
#include "Tilemap.h"

namespace MapEditCanvas
{
	namespace
	{
		constexpr int Cell = VillageMap::CellSize;
		constexpr COLORREF Ink = RGB(17, 34, 49);
		constexpr COLORREF Teal = RGB(80, 238, 221);
		constexpr COLORREF Gold = RGB(255, 205, 87);
		constexpr COLORREF Mint = RGB(134, 255, 177);
		constexpr COLORREF Violet = RGB(223, 154, 255);
		constexpr COLORREF Coral = RGB(255, 116, 100);

		// Cache three 32px overlays in one premultiplied BGRA strip.
		struct GridStrip
		{
			HDC dc = ::CreateCompatibleDC(nullptr);
			HBITMAP bitmap = nullptr;

			GridStrip()
			{
				if (!dc) return;
				BITMAPINFO info{};
				info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
				info.bmiHeader.biWidth = Cell * 3;
				info.bmiHeader.biHeight = -Cell;
				info.bmiHeader.biPlanes = 1;
				info.bmiHeader.biBitCount = 32;
				void* bits = nullptr;
				bitmap = ::CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
				if (!bitmap) return;

				auto pixel = [](COLORREF rgb, uint32 alpha) {
					return (alpha << 24) | (GetRValue(rgb) * alpha / 255 << 16)
						| (GetGValue(rgb) * alpha / 255 << 8) | (GetBValue(rgb) * alpha / 255);
				};
				for (int y = 0; y < Cell; ++y)
				{
					auto* row = static_cast<uint32*>(bits) + y * Cell * 3;
					for (int x = 0; x < Cell; ++x)
					{
						const int dx = std::abs(x - Cell / 2), dy = std::abs(y - Cell / 2);
						const bool edge = x == 0 || y == 0;
						row[x] = edge ? pixel(Ink, 72) : 0;
						row[Cell + x] = edge ? pixel(Ink, 112) : pixel(RGB(152, 36, 43), 104);
						if (dx <= 4 && dy <= 4 && std::abs(dx - dy) <= 1)
							row[Cell + x] = dx == dy ? pixel(RGB(255, 188, 157), 230) : pixel(RGB(89, 27, 28), 142);
						row[2 * Cell + x] = pixel(Ink, edge ? 92 : 65);
					}
				}
				::SelectObject(dc, bitmap);
			}

			~GridStrip()
			{
				if (dc) ::DeleteDC(dc);
				if (bitmap) ::DeleteObject(bitmap);
			}
		};

		// Different destinations may share one tile, including an arrival and several exits.
		constexpr int Arrival = 1 << 4;
		constexpr char Directions[] = "LRUD";
		constexpr POINT Steps[] = { {-1, 0}, {1, 0}, {0, -1}, {0, 1} };

		uint8 DirectionBit(char direction)
		{
			for (int i = 0; i < 4; ++i)
				if (Directions[i] == direction)
					return static_cast<uint8>(1 << i);
			return 0;
		}

		void DrawPortal(HDC dc, int cx, int cy, int flags, int selection)
		{
			::SetDCBrushColor(dc, selection ? Violet : Teal);
			::RoundRect(dc, cx - 15, cy - 15, cx + 16, cy + 16, 8, 8);
			::SetDCBrushColor(dc, Ink);
			::RoundRect(dc, cx - 13, cy - 13, cx + 14, cy + 14, 6, 6);
			for (int i = 0; i < 4; ++i)
			{
				const int bit = 1 << i;
				if (!((flags | selection) & bit)) continue;
				const auto [dx, dy] = Steps[i];
				const POINT arrow[] = {
					{ cx + 13 * dx, cy + 13 * dy },
					{ cx + 5 * dx + 5 * dy, cy + 5 * dy - 5 * dx },
					{ cx + 5 * dx - 5 * dy, cy + 5 * dy + 5 * dx }
				};
				::SetDCBrushColor(dc, selection & bit ? Violet : Teal);
				::Polygon(dc, arrow, 3);
			}
			if (flags & Arrival)
			{
				::SetDCBrushColor(dc, Gold);
				::Ellipse(dc, cx - 4, cy - 4, cx + 5, cy + 5);
			}
		}

		void DrawLandmark(HDC dc, int x, int y, bool shop)
		{
			auto box = [&](int left, int top, int width, int height, COLORREF color) {
				::SetDCBrushColor(dc, color);
				::PatBlt(dc, x + left, y + top, width, height, PATCOPY);
			};
			::SetDCBrushColor(dc, Ink);
			::RoundRect(dc, x + 3, y + 3, x + 30, y + 30, 10, 10);
			if (shop)
			{
				box(9, 15, 14, 9, Gold);
				box(11, 17, 5, 4, Ink);
				box(18, 17, 3, 7, Ink);
				for (int i = 0; i < 4; ++i)
					box(8 + 4 * i, 9, 4, 5, i % 2 ? Gold : RGB(255, 246, 200));
			}
			else
			{
				box(10, 8, 2, 15, Mint);
				box(8, 22, 7, 2, Mint);
				box(12, 9, 6, 7, Mint);
				box(18, 11, 5, 7, Mint);
			}
		}
	}

	void Paint(HDC hdc, Tilemap& tiles, VillageMap::Id mapId,
		const std::vector<VillageMap::Portal>& portals, const VillageMap::Portal* source,
		Vec2Int cursor, Vec2 offset, bool portalMode, bool showGrid, bool plainGrid, bool showCollision)
	{
		const auto& world = VillageMap::Data();
		const auto& map = VillageMap::Map(mapId);
		const auto& grid = tiles.GetTiles();
		static const GridStrip strip;
		const auto saved = ::SaveDC(hdc);
		if (!saved) return;
		::IntersectClipRect(hdc, View.left, View.top, View.right, View.bottom);
		const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
		::SelectObject(hdc, brush);
		::SelectObject(hdc, ::GetStockObject(NULL_PEN));

		// Accumulate the direction bits first so drawing one exit never erases another.
		uint8 markers[VillageMap::Height][VillageMap::Width]{};
		for (const auto& p : portals)
		{
			if (p.from == mapId) markers[p.y][p.x] |= DirectionBit(p.direction);
			if (p.to == mapId) markers[p.destY][p.destX] |= Arrival;
		}

		const int ox = static_cast<int>(offset.x), oy = static_cast<int>(offset.y);
		const int firstX = ox < View.left ? (View.left - ox) / Cell : 0;
		const int firstY = oy < View.top ? (View.top - oy) / Cell : 0;
		for (int y = firstY; y < VillageMap::Height && oy + y * Cell < View.bottom; ++y)
		{
			const int top = oy + y * Cell;
			for (int x = firstX; x < VillageMap::Width && ox + x * Cell < View.right; ++x)
			{
				const int left = ox + x * Cell;
				const bool shop = map.merchantX == x && map.merchantY == y;
				const bool spawn = world.startMap == mapId && world.spawnX == x && world.spawnY == y;
				const bool blocked = grid[y][x].value != 0 || shop;
				if ((showGrid || (showCollision && blocked)) && strip.bitmap)
				{
					const int index = !plainGrid && blocked ? (portalMode ? 2 : 1) : 0;
					::AlphaBlend(hdc, left, top, Cell, Cell, strip.dc, index * Cell, 0, Cell, Cell,
						{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
				}

				if (plainGrid) continue;
				const bool selected = source && source->from == mapId && source->x == x && source->y == y;
				if (selected || markers[y][x])
					DrawPortal(hdc, left + Cell / 2, top + Cell / 2, markers[y][x],
						selected ? DirectionBit(source->direction) : 0);
				else if (spawn || shop)
					DrawLandmark(hdc, left, top, shop);

				if (cursor.x != x || cursor.y != y) continue;
				RECT r{ left, top, left + Cell, top + Cell };
				const COLORREF hover = portalMode && blocked ? Coral : RGB(255, 255, 255);
				for (int i = 0; i < 3; ++i)
				{
					::SetDCBrushColor(hdc, i == 0 ? Ink : hover);
					::FrameRect(hdc, &r, brush);
					::InflateRect(&r, -1, -1);
				}
			}
		}
		::RestoreDC(hdc, saved);
	}
}
