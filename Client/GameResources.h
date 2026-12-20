#pragma once
#include "../Common/VillageMap.h"
#include <unordered_map>

class Scene;
class Actor;

// Game resource registration (textures, sprites, flipbooks, sounds).
// ResMgr only loads/caches; what the game uses is decided here.
namespace GameResources
{
	void LoadAll();
	// The editor keeps placement identity separate from draw order and sprite position.
	using PropIndex = std::unordered_map<Actor*, VillageMap::DrawOrderKey>;
	void AddMap(Scene& scene, VillageMap::Id map, PropIndex* editor = nullptr);

	// Textures
	void LoadTextures();

	// Sprites
	void LoadSprites();

	// Flipbooks
	void LoadPlayer();
	void LoadNpc();
	void LoadMonster();
	void LoadProjectiles();
	void LoadEffect();
}
