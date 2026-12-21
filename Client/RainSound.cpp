#include "pch.h"
#include "RainSound.h"
#include "SoundMgr.h"
#include "TimeMgr.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr int SampleRate = 22050;
	constexpr int LoopSamples = SampleRate * 8;

	void MakeRain(short* samples)
	{
		float air = 0.f, body = 0.f, rumble = 0.f;
		float splash = 0.f, phase = 0.f, pitch = 0.f;

		// Replay the same excitation once so the filters and droplets wrap at the seam.
		for (int pass = 0; pass < 2; ++pass)
		{
			unsigned seed = 199507u;
			auto random = [&seed]() {
				seed = seed * 1664525u + 1013904223u;
				return float(seed >> 8) / 16777216.f;
			};
			for (int i = 0; i < LoopSamples; ++i)
			{
				// Two low passes soften the hiss. Subtract the slow component to cut rumble.
				air += 0.55f * (2.f * random() - 1.f - air);
				body += 0.33f * (air - body);
				rumble += 0.03f * (body - rumble);

				// Short, irregular splashes over the more distant rain.
				if (random() < 0.001f)
				{
					splash = 0.3f + random();
					phase = 0.f;
					pitch = 0.22f + 0.65f * random();
				}
				phase += pitch;
				splash *= 0.993f;
				if (pass)
				{
					const float drop = splash * (2600.f * air + 900.f * std::sin(phase));
					samples[i] = static_cast<short>(2400.f * (body - rumble) + drop);
				}
			}
		}
	}
}

bool RainSound::CreateBuffer()
{
	auto* device = GET(SoundMgr)->GetSoundDevice();
	if (!device)
		return false;

	WAVEFORMATEX format{ WAVE_FORMAT_PCM, 1, SampleRate, SampleRate * 2, 2, 16, 0 };
	DSBUFFERDESC desc{};
	desc.dwSize = sizeof(desc);
	desc.dwFlags = DSBCAPS_STATIC | DSBCAPS_CTRLVOLUME;
	desc.dwBufferBytes = LoopSamples * sizeof(short);
	desc.lpwfxFormat = &format;
	if (FAILED(device->CreateSoundBuffer(&desc, _buffer.GetAddressOf(), nullptr)))
		return false;

	std::vector<short> samples(LoopSamples);
	MakeRain(samples.data());
	void* data = nullptr;
	DWORD size = 0;
	if (FAILED(_buffer->Lock(0, desc.dwBufferBytes, &data, &size, nullptr, nullptr, 0)))
		return false;

	if (size == desc.dwBufferBytes)
		std::memcpy(data, samples.data(), size);
	return SUCCEEDED(_buffer->Unlock(data, size, nullptr, 0)) && size == desc.dwBufferBytes;
}

RainSound::~RainSound()
{
	if (_buffer && _level)
		_buffer->Stop();
}

void RainSound::Update(float intensity, bool indoors)
{
	const float target = std::clamp(intensity, 0.f, 1.f) * (indoors ? 0.32f : 1.f);
	if (_unavailable || target == _gain)
		return;

	// Ease changes at doorways and avoid redundant mixer calls between volume steps.
	const float step = DT * 3.f;
	_gain = target == 0.f ? 0.f : std::clamp(target, _gain - step, _gain + step);
	const int level = static_cast<int>(_gain * 512.f + 0.5f);
	if (level == _level)
		return;

	const bool start = _level == 0;
	_level = level;
	if (level == 0)
	{
		_buffer->Stop();
		return;
	}

	// DirectSound measures attenuation in hundredths of a decibel.
	const LONG volume = static_cast<LONG>(2000.f * std::log10(level / 512.f));
	if ((!_buffer && !CreateBuffer()) || FAILED(_buffer->SetVolume(volume)) ||
		(start && FAILED(_buffer->Play(0, 0, DSBPLAY_LOOPING))))
	{
		_buffer.Reset();
		_unavailable = true;
	}
}
