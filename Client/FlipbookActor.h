#pragma once
#include "Actor.h"

class Flipbook;
struct FlipbookInfo;

class FlipbookActor : public Actor
{
	using Super = Actor;
public:
	FlipbookActor();
	virtual ~FlipbookActor() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc);

	void SetFlipbook(Flipbook* flipbook);
	void Reset();

	bool IsAnimationEnded();

protected:
	virtual void TickAnimation();
	virtual void RenderFrame(HDC dc, const FlipbookInfo& clip, int32 frame, int x, int y) const;
	void SetClipTime(float elapsed);

	Flipbook* _flipbook = nullptr;
	float _sumTime = 0.f;
	int32 _idx = 0;
};

