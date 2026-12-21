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
	constexpr int ThunderSamples = SampleRate * 23 / 10;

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

	void MakeThunder(short* samples)
	{
		// The short crack gives way to a band of rolling low frequencies.
		// Subtract the slowest filter to keep DC out of the speaker signal.
		unsigned seed = 199507u;
		float sharp = 0.f, body = 0.f, low = 0.f, sub = 0.f;
		for (int i = 0; i < ThunderSamples; ++i)
		{
			seed = seed * 1664525u + 1013904223u;
			const float noise = float(seed >> 8) / 8388608.f - 1.f;
			sharp += .20f * (noise - sharp);
			body += .05f * (sharp - body);
			low += .027f * (body - low);
			sub += .009f * (low - sub);

			const float t = float(i) / SampleRate;
			auto echo = [t](float at, float falloff) { return (std::max)(0.f, 1.f - std::abs(t - at) * falloff); };
			const float hit = echo(0.f, 6.f);
			const float tail = 1.f - float(i) / ThunderSamples;
			const float roll = .7f + .38f * echo(.34f, 4.f) + .42f * echo(1.f, 2.3f) + .26f * echo(1.64f, 3.f);
			const float crack = 3900.f * (sharp - body) * hit * hit;
			const float rumble = (8300.f * (body - low) + 33750.f * (low - sub)) * roll * tail;
			const float sample = (crack + rumble) * (std::min)(1.f, t * 65.f);
			samples[i] = static_cast<short>(std::clamp(sample, -12000.f, 12000.f));
		}
	}

	bool CreateBuffer(Microsoft::WRL::ComPtr<IDirectSoundBuffer>& buffer, int count,
		void (*generate)(short*), DWORD flags = 0)
	{
		auto* device = GET(SoundMgr)->GetSoundDevice();
		if (!device)
			return false;

		WAVEFORMATEX format{ WAVE_FORMAT_PCM, 1, SampleRate, SampleRate * 2, 2, 16, 0 };
		DSBUFFERDESC desc{};
		desc.dwSize = sizeof(desc);
		desc.dwFlags = DSBCAPS_STATIC | DSBCAPS_CTRLVOLUME | flags;
		desc.dwBufferBytes = static_cast<DWORD>(count * sizeof(short));
		desc.lpwfxFormat = &format;
		if (FAILED(device->CreateSoundBuffer(&desc, buffer.GetAddressOf(), nullptr)))
			return false;

		std::vector<short> samples(count);
		generate(samples.data());
		void* data = nullptr;
		DWORD size = 0;
		if (FAILED(buffer->Lock(0, desc.dwBufferBytes, &data, &size, nullptr, nullptr, 0)))
			return false;

		if (size == desc.dwBufferBytes)
			std::memcpy(data, samples.data(), size);
		return SUCCEEDED(buffer->Unlock(data, size, nullptr, 0)) && size == desc.dwBufferBytes;
	}
}

RainSound::~RainSound()
{
	if (_buffer && _level)
		_buffer->Stop();
	if (_thunder)
		_thunder->Stop();
}

void RainSound::UpdateThunder(uint64 now, uint64 strike, bool indoors)
{
	if (_thunderUnavailable) return;
	const auto elapsed = now >= _lastWorldMs ? now - _lastWorldMs : _lastWorldMs - now;
	_lastWorldMs = now;
	if (strike != _strikeMs || elapsed > 1500)
	{
		// A world switch, clock jump or weather reset discards any old roll.
		// Only arm a flash that this client can still see.
		if (_thunder) _thunder->Stop();
		_strikeMs = strike;
		_armed = strike && now && now <= strike;
	}
	if (!strike || now < strike) return;

	// The same strike has the same distance and pitch for every listener.
	const unsigned seed = unsigned(strike ^ (strike >> 32)) * 2654435761u;
	const unsigned delay = 600 + (seed >> 8) % 901;
	const uint64 age = now - strike;
	if (age < delay) return;
	const bool start = _armed;
	_armed = false;
	if (start && age > delay + 400) return;
	if (!start && (!_thunder || indoors == _indoors)) return;

	_indoors = indoors;
	const LONG volume = -LONG(delay - 600) / 3 - (indoors ? 960 : 0);
	const DWORD rate = SampleRate * (92 + seed % 17) / 100;
	if ((!_thunder && !CreateBuffer(_thunder, ThunderSamples, MakeThunder, DSBCAPS_CTRLFREQUENCY)) ||
		FAILED(_thunder->SetVolume(volume)) ||
		(start && (FAILED(_thunder->SetCurrentPosition(0)) || FAILED(_thunder->SetFrequency(rate)) ||
			FAILED(_thunder->Play(0, 0, 0)))))
	{
		_thunder.Reset();
		_thunderUnavailable = true;
	}
}

void RainSound::Update(float intensity, bool indoors, uint64 worldMs, uint64 lightningMs)
{
	UpdateThunder(worldMs, intensity > 0.f ? lightningMs : 0, indoors);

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
	if ((!_buffer && !CreateBuffer(_buffer, LoopSamples, MakeRain)) || FAILED(_buffer->SetVolume(volume)) ||
		(start && FAILED(_buffer->Play(0, 0, DSBPLAY_LOOPING))))
	{
		_buffer.Reset();
		_unavailable = true;
	}
}
