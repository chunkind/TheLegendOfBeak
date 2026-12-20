#pragma once
#include "Projectile.h"

class GameScene;
class Player;

class Arrow : public Projectile
{
	using Super = Projectile;

public:
	Arrow();
	virtual ~Arrow() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc) override;

	virtual void TickIdle() override;
	virtual void TickMove() override;

	virtual void UpdateAnimation() override;

	static void Launch(GameScene& scene, Player& shooter);
	static void ShowSkillShot(GameScene& scene, Player& shooter, Dir dir, int range);

private:
	uint64 _shooterId = 0;
	int _visualCells = -1; // -1 is a normal arrow. Skill shots never request damage.
	Flipbook* _flipbookMove[4] = {};
};

