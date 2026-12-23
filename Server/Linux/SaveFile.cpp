#include "../../Common/SaveFile.h"
#include <filesystem>
#include <sys/file.h>
#include <unistd.h>
#include <fcntl.h>

namespace SaveFile
{
	namespace fs = std::filesystem;

	std::wstring Directory(const wchar_t* role)
	{
		auto root = std::getenv("BEAK_SAVE_DIR");
		fs::path path = fs::path(root ? root : "saves") / role;
		std::error_code ec;
		fs::create_directories(path, ec);
		if (ec) return {};
		return path.wstring() + L"/";
	}

	bool Lease::Acquire(const std::wstring& path)
	{
		if (fd >= 0) return false;
		fd = ::open(fs::path(path).c_str(), O_CREAT | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
		if (fd < 0) return false;
		if (::flock(fd, LOCK_EX | LOCK_NB) == 0) return true;
		Release();
		return false;
	}

	void Lease::Release()
	{
		if (fd >= 0) ::close(fd);
		fd = -1;
	}

	Result Read(const std::wstring& path, std::string& data)
	{
		data.clear();
		int fd = ::open(fs::path(path).c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
		if (fd < 0) return errno == ENOENT ? Result::Missing : Result::Error;
		char bytes[MaxBytes + 1];
		size_t size = 0;
		while (size < sizeof(bytes))
		{
			auto n = ::read(fd, bytes + size, sizeof(bytes) - size);
			if (n < 0 && errno == EINTR) continue;
			if (n < 0) { ::close(fd); return Result::Error; }
			if (!n) break;
			size += n;
		}
		::close(fd);
		if (!size || size > MaxBytes) return Result::Error;
		data.assign(bytes, size);
		return Result::Ok;
	}

	bool Write(const std::wstring& path, const std::string& data)
	{
		if (path.empty() || data.empty() || data.size() > MaxBytes) return false;
		const fs::path target(path), temp(path + L".tmp");
		int fd = ::open(temp.c_str(), O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
		if (fd < 0) return false;
		// 쓰기가 끝나기 전까지 기존 캐릭터 파일은 유지한다.
		bool ok = ::write(fd, data.data(), data.size()) == ssize_t(data.size()) && ::fsync(fd) == 0;
		if (::close(fd) == 0 && ok && ::rename(temp.c_str(), target.c_str()) == 0)
		{
			int dir = ::open(target.parent_path().c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC);
			if (dir < 0) return false;
			ok = ::fsync(dir) == 0;
			::close(dir);
			return ok;
		}
		::unlink(temp.c_str());
		return false;
	}
}
