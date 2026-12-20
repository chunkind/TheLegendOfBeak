#pragma once
#include "Scene.h"

class Video;

class VideoScene : public Scene
{
public:
	void Init() override;
	void Update() override;
	void Render(HDC) override {} // MCI paints its own child window.

private:
	Video* _currentVideo = nullptr;
};
