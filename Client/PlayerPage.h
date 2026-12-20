#pragma once

namespace PaperUI
{
	// The same 480 x 360 paper and 32 x 32 close control as the shop.
	constexpr int Left = (GWinSizeX - 480) / 2;
	constexpr int Top = (GWinSizeY - 360) / 2;
	constexpr COLORREF Ink = RGB(61, 33, 25);
	constexpr COLORREF Umber = RGB(123, 72, 43);
	constexpr COLORREF Jade = RGB(28, 80, 76);
	constexpr COLORREF Gold = RGB(255, 214, 128);
	inline void Fill(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		const RECT rect{ x, y, x + w, y + h };
		::SetDCBrushColor(dc, color);
		::FillRect(dc, &rect, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	inline void Label(HDC dc, int left, int right, int y, const std::wstring& text, HFONT font,
		COLORREF color, UINT align = DT_CENTER)
	{
		RECT r{ left, y - 15, right, y + 15 };
		::SelectObject(dc, font);
		::SetTextColor(dc, color);
		::DrawTextW(dc, text.c_str(), -1, &r,
			align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	}
}
