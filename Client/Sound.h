#pragma once
#include "Res.h"
#include <wrl/client.h>

enum class SoundType
{
	BGM,
	Normal,
};

class Sound : public Res
{
public:
	Sound();
	~Sound() override = default;

	bool LoadWave(fs::path fullPath);
	void Play(bool loop = false);
	void Stop(bool reset = false);

private:
	virtual void LoadFile(const wstring& path) {}
	virtual void SaveFile(const wstring& path) {}

private:
	Microsoft::WRL::ComPtr<IDirectSoundBuffer> _soundBuffer;
};
