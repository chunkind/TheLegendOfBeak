#pragma once
#include "SpriteActor.h"

namespace AquariumArt
{
	class Cabinet final : public SpriteActor
	{
	public:
		void Render(HDC dc) override;
	};

	void DrawHint(HDC dc);
	void DrawPreview(HDC dc, int left, int top, const Protocol::AquariumState& tank, uint64 fedAt);
}
