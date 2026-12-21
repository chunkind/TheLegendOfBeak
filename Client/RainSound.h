#pragma once
#include <wrl/client.h>

class RainSound
{
public:
	RainSound() = default;
	~RainSound();
	RainSound(const RainSound&) = delete;
	RainSound& operator=(const RainSound&) = delete;

	void Update(float intensity, bool indoors, uint64 worldMs, uint64 lightningMs);

private:
	void UpdateThunder(uint64 now, uint64 strike, bool indoors);

	Microsoft::WRL::ComPtr<IDirectSoundBuffer> _buffer;
	float _gain = 0.f;
	int _level = 0;
	bool _unavailable = false;

	Microsoft::WRL::ComPtr<IDirectSoundBuffer> _thunder;
	uint64 _strikeMs = 0;
	uint64 _lastWorldMs = 0;
	bool _armed = false;
	bool _indoors = false;
	bool _thunderUnavailable = false;
};
