#pragma once
#include "../Common/VillageMap.h"
#include <unordered_map>

class Scene;
class Actor;
class SpriteActor;
class PlacementShadows;
class MapFloor;
class RooftopResidents;

// Game resource registration (textures, sprites, flipbooks, sounds).
// ResMgr only loads/caches; what the game uses is decided here.
namespace GameResources
{
	void LoadAll();
	// The editor keeps placement identity separate from draw order and sprite position.
	using PropIndex = std::unordered_map<Actor*, VillageMap::DrawOrderKey>;
	VillageMap::PlacementOffset ClampOffset(VillageMap::Id map, const SpriteActor& prop,
		Vec2 origin, VillageMap::PlacementOffset offset);
	Vec2 OffsetPosition(Vec2 origin, VillageMap::PlacementOffset offset);
	SpriteActor* CreatePlacementCopy(VillageMap::Id map, SpriteActor& source, Vec2 origin,
		VillageMap::PlacementOffset shift, PlacementShadows* shadows);
	struct MapLayers
	{
		MapFloor* floor = nullptr;
		PlacementShadows* shadows = nullptr;
		RooftopResidents* streetView = nullptr;
	};
	MapLayers AddMap(Scene& scene, VillageMap::Id map, PropIndex* editor = nullptr,
		const VillageMap::FloorTiles* draft = nullptr);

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
