#pragma once
#include <string>
#include <cstdint>
#ifdef _WIN32
#include <windows.h>
#endif

// Shared by the Windows client and server. Neither the working directory nor the
// location of a Debug/Release binary should determine which profile is loaded.
namespace SaveFile
{
	enum class Result { Ok, Missing, Error };
	constexpr std::uint32_t MaxBytes = 4096;
#ifdef _WIN32

	inline bool EnsureDirectory(const std::wstring& path)
	{
		if (::CreateDirectoryW(path.c_str(), nullptr)) return true;
		const auto attrs = ::GetFileAttributesW(path.c_str());
		return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	inline std::wstring Directory(const wchar_t* role)
	{
		wchar_t root[MAX_PATH];
		const DWORD length = ::GetEnvironmentVariableW(L"LOCALAPPDATA", root, MAX_PATH);
		if (!length || length >= MAX_PATH) return {};
		auto dir = std::wstring(root, length) + L"\\TheLegendOfBeak";
		if (!EnsureDirectory(dir)) return {};
		dir += L"\\";
		dir += role;
		if (!EnsureDirectory(dir)) return {};
		return dir + L"\\";
	}

	#else
	std::wstring Directory(const wchar_t* role);
#endif

	// Never interpret bytes from a packet as a pathname.
	inline std::wstring ProfileName(const std::string& id)
	{
		if (id.size() != 16 || id.find_first_not_of('\0') == std::string::npos) return {};
		constexpr wchar_t hex[] = L"0123456789abcdef";
		std::wstring name;
		for (unsigned char byte : id)
		{
			name += hex[byte >> 4];
			name += hex[byte & 15];
		}
		return name;
	}

	#ifdef _WIN32
	// The open handle owns the lock, so even an abnormal exit releases it.
	class Lease
	{
	public:
		Lease() = default;
		Lease(const Lease&) = delete;
		Lease& operator=(const Lease&) = delete;
		~Lease() { Release(); }

		bool Acquire(const std::wstring& path)
		{
			if (_handle != INVALID_HANDLE_VALUE) return false;
			_handle = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			return _handle != INVALID_HANDLE_VALUE;
		}

		void Release()
		{
			if (_handle != INVALID_HANDLE_VALUE) ::CloseHandle(_handle);
			_handle = INVALID_HANDLE_VALUE;
		}

	private:
		HANDLE _handle = INVALID_HANDLE_VALUE;
	};

	inline Result Read(const std::wstring& path, std::string& data)
	{
		data.clear();
		HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return ::GetLastError() == ERROR_FILE_NOT_FOUND ? Result::Missing : Result::Error;
		char bytes[MaxBytes + 1];
		DWORD size = 0;
		const bool read = ::ReadFile(file, bytes, sizeof(bytes), &size, nullptr) != FALSE;
		::CloseHandle(file);
		if (!read || !size || size > MaxBytes) return Result::Error;
		data.assign(bytes, size);
		return Result::Ok;
	}

	// Writers hold their profile lease. Replace only after the whole new record is on disk.
	inline bool Write(const std::wstring& path, const std::string& data)
	{
		if (path.empty() || data.empty() || data.size() > MaxBytes) return false;
		const auto temp = path + L".tmp";
		HANDLE file = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
			FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE) return false;
		DWORD count = 0;
		const bool complete = ::WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &count, nullptr)
			&& count == data.size() && ::FlushFileBuffers(file);
		::CloseHandle(file);
		if (complete && ::MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			return true;
		::DeleteFileW(temp.c_str());
		return false;
	}
#else
	class Lease
	{
	public:
		Lease() = default;
		Lease(const Lease&) = delete;
		Lease& operator=(const Lease&) = delete;
		~Lease() { Release(); }
		bool Acquire(const std::wstring& path);
		void Release();
	private:
		int fd = -1;
	};

	Result Read(const std::wstring& path, std::string& data);
	bool Write(const std::wstring& path, const std::string& data);
#endif
}
