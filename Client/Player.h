#pragma once

#include "FlipbookActor.h"
#include "Creature.h"
#include "FishingUI.h"
#include <deque>

class Flipbook;
class Texture;
class Collider;
class GameScene;
class BoxCollider;

class Player : public Creature
{
	using Super = Creature;
public:
	explicit Player(Protocol::PlayerCharacter character);
	virtual ~Player() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	void Render(HDC hdc) override;
	void RenderOverlay(HDC hdc) override;
	void RenderPortrait(HDC dc, int centerX, int bottom) const;

protected:
	virtual void TickIdle() override;
	virtual void TickMove() override;
	virtual void TickSkill() override;

	virtual void UpdateAnimation() override;
	virtual void TickAnimation() override;
	void RenderFrame(HDC dc, const FlipbookInfo& clip, int32 frame, int x, int y) const override;
	virtual bool TryMove();

public:
	void PlaySkill(GameScene& scene, const Protocol::S_SkillCast& cast);
	FishingUI& FishingLine() { return _fishing; }
	void SyncCombatStats();
	void ApplyLevelStats(uint32 level);
	void ApplyRemoteMove(const Protocol::ObjectInfo& update);
	// The equipped item is the sole source of attack style, including after a map transfer.
	bool UsesBow() const { return info.weapon() == Protocol::GEAR_BOW; }
	WeaponType GetWeaponType() const
	{
		return UsesBow() ? WeaponType::OBJECT_WEAPON_TYPE_BOW : WeaponType::OBJECT_WEAPON_TYPE_SWORD;
	}

private:
	void RenderGear(HDC dc, Protocol::GearItem item, const FlipbookInfo& clip, int32 frame,
		int x, int y, int height) const;
	FishingUI _fishing;
	ULONGLONG _healUntil = 0;
	ULONGLONG _dodgeUntil = 0;
	Texture* _gearAtlas = nullptr;
	Texture* _clothesAtlas = nullptr;
	struct RemoteStep
	{
		Vec2 target;
		Dir facing;
	};
	std::deque<RemoteStep> _remoteSteps;
	float _remoteDelay = 0.f;
	void AdvanceRemoteWalk(float dt);

protected:
	Flipbook* _flipbookIdle[4] = {};
	Flipbook* _flipbookMove[4] = {};
	Flipbook* _flipbookAttack[4] = {};
	Flipbook* _flipbookBow[4] = {};

	float _walkDistance = 0.f;
};

