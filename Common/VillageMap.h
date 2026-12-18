#pragma once

#include <stdexcept>
#include <string>
#include <windows.h>

namespace VillageMap
{
	constexpr int CellSize = 32;
	constexpr int Width = 100;
	constexpr int Height = 100;
	constexpr wchar_t CollisionFile[] = L"Tilemap\\Tilemap_01.txt";
	constexpr int MerchantX = 17;
	constexpr int MerchantY = 20;

	// The client and server executables are built at different depths in the checkout.
	inline std::wstring ResourceRoot()
	{
		wchar_t module[32768];
		const auto length = ::GetModuleFileNameW(nullptr, module, _countof(module));
		if (length == 0 || length >= _countof(module))
			throw std::runtime_error("Cannot locate the game executable");

		std::wstring dir(module, length);
		for (auto sep = dir.rfind(L'\\'); sep != std::wstring::npos; sep = dir.rfind(L'\\'))
		{
			dir.resize(sep);
			const auto resources = dir + L"\\Resources\\";
			if (::GetFileAttributesW((resources + CollisionFile).c_str()) != INVALID_FILE_ATTRIBUTES)
				return resources;
		}
		throw std::runtime_error("Cannot locate Resources/Tilemap/Tilemap_01.txt");
	}
}
