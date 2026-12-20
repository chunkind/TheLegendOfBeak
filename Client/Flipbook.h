#pragma once
#include "Res.h"

class Texture;

struct FlipbookInfo
{
	Texture* texture = nullptr;
	wstring name;
	Vec2Int size = {};
	int32 start = 0;
	int32 end = 0;
	int32 line = 0;
	float duration = 1.f;
	bool loop = true;
	bool useAlpha = false;
	vector<float> frameEnds; // Optional cumulative end times in seconds.
	int32 layerStart = -1; // Optional first column in a synchronized overlay atlas.
};

class Flipbook : public Res
{
public:
	Flipbook();
	virtual ~Flipbook();

	void SetInfo(const FlipbookInfo& info) { _info = info; }
	const FlipbookInfo& GetInfo() const { return _info; }

private:
	FlipbookInfo _info;
};

