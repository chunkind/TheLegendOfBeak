#include "pch.h"
#include "Sound.h"
#include "SoundMgr.h"
#include <mmreg.h>

Sound::Sound()
{

}

bool Sound::LoadWave(fs::path fullPath)
{
	auto device = GET(SoundMgr)->GetSoundDevice();
	if (!device || fullPath.extension() != L".wav")
		return false;

	HMMIO file = ::mmioOpen((WCHAR*)fullPath.c_str(), NULL, MMIO_READ);
	if (file == 0)
	{
		::MessageBox(NULL, L"사운드 파일 없음", L"", MB_OK);
		return false;
	}

	auto closeFile = [](HMMIO handle) { ::mmioClose(handle, 0); };
	unique_ptr<remove_pointer_t<HMMIO>, decltype(closeFile)> fileGuard(file, closeFile);

	MMCKINFO parent = {};
	parent.fccType = mmioFOURCC('W', 'A', 'V', 'E');
	if (::mmioDescend(file, &parent, nullptr, MMIO_FINDRIFF) != MMSYSERR_NOERROR)
		return false;

	MMCKINFO child = {};
	child.ckid = mmioFOURCC('f', 'm', 't', ' ');
	WAVEFORMATEXTENSIBLE format = {};
	if (::mmioDescend(file, &child, &parent, MMIO_FINDCHUNK) != MMSYSERR_NOERROR ||
		child.cksize < sizeof(PCMWAVEFORMAT) || child.cksize > sizeof(format))
		return false;

	const LONG formatSize = static_cast<LONG>(child.cksize);
	if (::mmioRead(file, reinterpret_cast<char*>(&format), formatSize) != formatSize ||
		::mmioAscend(file, &child, 0) != MMSYSERR_NOERROR ||
		(format.Format.cbSize && sizeof(WAVEFORMATEX) + format.Format.cbSize > child.cksize))
		return false;

	child.ckid = mmioFOURCC('d', 'a', 't', 'a');
	if (::mmioDescend(file, &child, &parent, MMIO_FINDCHUNK) != MMSYSERR_NOERROR)
		return false;

	DSBUFFERDESC desc = {};
	desc.dwBufferBytes = child.cksize;
	desc.dwSize = sizeof(desc);
	desc.dwFlags = DSBCAPS_STATIC;
	desc.lpwfxFormat = &format.Format;

	Microsoft::WRL::ComPtr<IDirectSoundBuffer> buffer;
	if (FAILED(device->CreateSoundBuffer(&desc, buffer.GetAddressOf(), nullptr)))
	{
		::MessageBox(NULL, L"사운드 버퍼 생성 실패", L"", MB_OK);
		return false;
	}

	void* write1 = nullptr;
	void* write2 = nullptr;
	DWORD len1 = 0;
	DWORD len2 = 0;
	if (FAILED(buffer->Lock(0, child.cksize, &write1, &len1, &write2, &len2, 0)))
		return false;

	const bool loaded = ::mmioRead(file, static_cast<char*>(write1), len1) == static_cast<LONG>(len1)
		&& (!len2 || ::mmioRead(file, static_cast<char*>(write2), len2) == static_cast<LONG>(len2));
	if (FAILED(buffer->Unlock(write1, len1, write2, len2)) || !loaded)
		return false;

	_soundBuffer = std::move(buffer);
	return true;
}

void Sound::Play(bool loop)
{
	if (!_soundBuffer)
		return;

	_soundBuffer->SetCurrentPosition(0);

	if (loop)
		_soundBuffer->Play(0, 0, DSBPLAY_LOOPING);
	else
		_soundBuffer->Play(0, 0, 0);
}

void Sound::Stop(bool reset)
{
	if (!_soundBuffer)
		return;

	_soundBuffer->Stop();

	if (reset)
		_soundBuffer->SetCurrentPosition(0);
}