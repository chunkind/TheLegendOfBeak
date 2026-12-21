#pragma once
#include "../Common/SaveFile.h"
#include <cstdint>

namespace WorldClockStore
{
	enum class Key { Offset, SummerStart };

	inline std::wstring Path(Key key)
	{
		const auto root = SaveFile::Directory(L"Server");
		if (root.empty()) return {};
		return root + (key == Key::Offset ? L"world-clock.dat" : L"world-calendar.dat");
	}

	inline bool Read(Key key, std::uint64_t& result)
	{
		const auto path = Path(key);
		if (path.empty()) return false;
		std::string data;
		// Accept existing decimal saves. Leave headroom for adding UTC and
		// computing the following sunrise even with a malformed clock file.
		if (SaveFile::Read(path, data) != SaveFile::Result::Ok || data.size() > 18)
			return false;
		std::uint64_t value = 0;
		for (const char ch : data)
		{
			if (ch < '0' || ch > '9') return false;
			value = value * 10 + (ch - '0');
		}
		result = value;
		return true;
	}

	inline bool Write(Key key, std::uint64_t value)
	{
		return SaveFile::Write(Path(key), std::to_string(value));
	}
}
