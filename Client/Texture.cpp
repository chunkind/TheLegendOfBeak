#include "pch.h"
#include "Texture.h"

Texture::Texture()
{

}

Texture::~Texture()
{
	// Delete the memory DC first so its bitmap is no longer selected.
	if (_hdc)
		::DeleteDC(_hdc);
	if (_bitmap)
		::DeleteObject(_bitmap);
}

Texture* Texture::LoadBmp(HWND hwnd, const wstring& path)
{
	HBITMAP bitmap = (HBITMAP)::LoadImage(nullptr, path.c_str(), IMAGE_BITMAP, 0, 0,
		LR_LOADFROMFILE | LR_CREATEDIBSECTION | LR_DEFAULTSIZE);
	if (!bitmap)
	{
		::MessageBox(hwnd, path.c_str(), L"Image Load Failed", MB_OK);
		return nullptr;
	}

	if (!_hdc)
		_hdc = ::CreateCompatibleDC(nullptr);

	BITMAP bit = {};
	if (!_hdc || !::GetObject(bitmap, sizeof(bit), &bit) || !::SelectObject(_hdc, bitmap))
	{
		::DeleteObject(bitmap);
		return nullptr;
	}

	// On first use the previous bitmap belongs to GDI.
	if (_bitmap)
		::DeleteObject(_bitmap);
	_bitmap = bitmap;
	_size.x = bit.bmWidth;
	_size.y = bit.bmHeight;

	return this;
}

HDC Texture::GetDC()
{
	return _hdc;
}
