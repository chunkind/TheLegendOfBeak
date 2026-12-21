#pragma once
#include "SpriteActor.h"

class HomeDoor final : public SpriteActor
{
public:
	enum class Kind { Outside, RoofOutside, Inside, Gate };

	HomeDoor(Kind kind, Vec2 anchor);
	void Tick() override;
	void Sync(uint32 elapsedMs);
	bool IsGate() const { return _kind == Kind::Gate; }
	bool IsMoving() const { return _started != 0; }

private:
	void ShowDoor(uint64 elapsed);

	static constexpr int Last = 6;
	const Kind _kind;
	Sprite* _frames[Last + 1] = {};
	uint64 _started = 0;
	float _gateOpen = 0.f;
};
