#pragma once

class Res;
class Texture;
class Sprite;
class Flipbook;
class Tilemap;
class Sound;
class Video;

class ResMgr
{
public:
	SING(ResMgr)

public:
	void Init(HWND hwnd, fs::path resourcePath);
	void Clear();

	const fs::path& GetResourcePath() { return _resourcePath; }

	Texture* GetTexture(const wstring& key) { return Find(_textures, key); }
	Texture* LoadTexture(const wstring& key, const wstring& path, uint32 transparent = RGB(255, 0, 255));

	Sprite* GetSprite(const wstring& key) { return Find(_sprites, key); }
	Sprite* CreateSprite(const wstring& key, Texture* texture, int32 x = 0, int32 y = 0, int32 cx = 0, int32 cy = 0);

	Flipbook* GetFlipbook(const wstring& key) { return Find(_flipbooks, key); }
	Flipbook* CreateFlipbook(const wstring& key);

	Tilemap* GetTilemap(const wstring& key) { return Find(_tilemaps, key); }
	Tilemap* CreateTilemap(const wstring& key);
	void SaveTilemap(const wstring& key, const wstring& path);
	Tilemap* LoadTilemap(const wstring& key, const wstring& path);

	Sound* GetSound(const wstring& key) { return Find(_sounds, key); }
	Sound* LoadSound(const wstring& key, const wstring& path);

	Video* GetVideo(const wstring& key) { return Find(_videos, key); }
	Video* LoadVideo(const wstring& key, const wstring& path);

private:
	template<class T>
	static T* Find(const unordered_map<wstring, T*>& cache, const wstring& key)
	{
		auto it = cache.find(key);
		return it == cache.end() ? nullptr : it->second;
	}

	HWND _hwnd;
	fs::path _resourcePath;

	unordered_map<wstring, Texture*>	_textures;
	unordered_map<wstring, Sprite*>		_sprites;
	unordered_map<wstring, Flipbook*>	_flipbooks;
	unordered_map<wstring, Tilemap*>	_tilemaps;
	unordered_map<wstring, Sound*>		_sounds;
	unordered_map<wstring, Video*>		_videos;
};