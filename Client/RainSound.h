#pragma once
#include <wrl/client.h>

class RainSound
{
public:
	RainSound() = default;
	~RainSound();
	RainSound(const RainSound&) = delete;
	RainSound& operator=(const RainSound&) = delete;

	void Update(float intensity, bool indoors);

private:
	bool CreateBuffer();

	Microsoft::WRL::ComPtr<IDirectSoundBuffer> _buffer;
	float _gain = 0.f;
	int _level = 0;
	bool _unavailable = false;
};
