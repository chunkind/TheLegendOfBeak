#pragma once
#include "../Common/VillageMap.h"

class Scene;

// Game resource registration (textures, sprites, flipbooks, sounds).
// ResMgr only loads/caches; what the game uses is decided here.
namespace GameResources
{
	void LoadAll();
	void AddMap(Scene& scene, LAYER_TYPE propLayer, VillageMap::Id map);

	// Textures
	void LoadTextures();

	// Sprites
	void LoadSprites();

	// Flipbooks
	void LoadPlayer();
	void LoadNpc();
	void LoadMonster();
	void LoadObjects();
	void LoadProjectiles();
	void LoadEffect();

	// Sounds
	void LoadSounds();
}
