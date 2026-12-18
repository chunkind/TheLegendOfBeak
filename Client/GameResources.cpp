#include "pch.h"
#include "GameResources.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "Scene.h"
#include "SpriteActor.h"
#include "Texture.h"
#include <algorithm>
#include <fstream>

namespace
{
	// 플립북 생성 헬퍼: 텍스처 키로 텍스처를 찾아 플립북을 만들고 정보를 채운다
	Flipbook* CreateFlipbook(const wstring& key, const wstring& textureKey, Vec2Int size, int32 start, int32 end, int32 line, float duration, bool loop = true)
	{
		Flipbook* fb = GET(ResMgr)->CreateFlipbook(key);
		fb->SetInfo({ GET(ResMgr)->GetTexture(textureKey), key, size, start, end, line, duration, loop });
		return fb;
	}
}

namespace GameResources
{
	// Load everything: textures -> sprites -> flipbooks -> sounds
	// ResMgr returns the existing resource when a key is already registered,
	// so calling this more than once is safe.
	void LoadAll()
	{
		LoadVillage();
		LoadTextures();
		LoadSprites();

		LoadPlayer();
		LoadNpc();
		LoadMonster();
		LoadObjects();
		LoadProjectiles();
		LoadEffect();

		LoadSounds();
	}

	void LoadSounds()
	{
		GET(ResMgr)->LoadSound(L"BGM", L"Sound\\BGM.wav");
		GET(ResMgr)->LoadSound(L"Attack", L"Sound\\Sword.wav");
	}

	void LoadVillage()
	{
		auto* resources = GET(ResMgr);
		auto* ground = resources->LoadTexture(L"Stage01", L"Sprite\\Map\\main01.bmp");
		resources->CreateSprite(L"Stage01", ground);
	}

	void AddVillageObjects(Scene& scene, LAYER_TYPE layer)
	{
		auto* resources = GET(ResMgr);
		const auto folder = resources->GetResourcePath() / L"Sprite\\Map";
		vector<SpriteActor*> props;
		auto place = [&](Sprite* sprite, float cellX, int cellY, Vec2Int pivot, bool alpha = false)
		{
			auto* prop = new SpriteActor();
			prop->SetSprite(sprite);
			prop->SetPivot(pivot);
			prop->SetAlpha(alpha);
			prop->SetLayer(layer);
			prop->SetPos({ (cellX + 0.5f) * GPixcelWidth, (cellY + 0.5f) * GPixcelHeight });
			props.push_back(prop);
		};

		// Village objects share the same atlas format. The anchor row controls depth.
		auto loadAtlas = [&](const wstring& name, const wstring& textureKey, const wstring& spritePrefix)
		{
			std::ifstream placements{ folder / (name + L".txt") };
			if (!placements)
				return;

			auto* sheet = resources->LoadTexture(textureKey, L"Sprite\\Map\\" + name + L".bmp");
			const auto size = sheet->GetSize();
			// Map cell, atlas rectangle and pivot relative to its top left.
			// Border trees can have their trunks outside the visible map.
			float cellX;
			int cellY, x, y, w, h, pivotX, pivotY;
			while (placements >> cellX >> cellY >> x >> y >> w >> h >> pivotX >> pivotY)
			{
				if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > size.x - w || y > size.y - h)
					continue;

				auto* sprite = resources->CreateSprite(std::format(L"{}_{}_{}", spritePrefix, x, y), sheet, x, y, w, h);
				place(sprite, cellX, cellY, { pivotX, pivotY }, true);
			}
		};

		// Decks sort behind the first walkable row. Rails and posts use their own rows.
		loadAtlas(L"main01_bridges", L"VillageBridges", L"VillageBridge");
		loadAtlas(L"main01_dock", L"VillageDock", L"VillageDock");

		// Place walls before lamps and other props on the same row.
		loadAtlas(L"main01_walls", L"VillageWalls", L"VillageWall");

		if (std::ifstream lamps{ folder / L"main01_lanterns.txt" })
		{
			auto* sheet = resources->LoadTexture(L"VillageLanterns", L"Sprite\\Map\\main01_lanterns.bmp");
			constexpr int frameWidth = 40;
			const auto size = sheet->GetSize();
			int x, y, frame;
			while (lamps >> x >> y >> frame)
			{
				if (x < 0 || x >= GMapWidth || y < 0 || y >= GMapHeight || frame < 0 || frame >= size.x / frameWidth)
					continue;

				auto* sprite = resources->CreateSprite(std::format(L"VillageLantern_{}", frame),
					sheet, frame * frameWidth, 0, frameWidth, size.y);
				place(sprite, static_cast<float>(x), y, { frameWidth / 2, size.y - GPixcelHeight / 2 });
			}
		}

		loadAtlas(L"main01_buildings", L"VillageBuildings", L"VillageBuilding");
		loadAtlas(L"main01_wells_jars", L"VillageWellsAndJars", L"VillageWellJar");
		loadAtlas(L"main01_jumak_furniture", L"VillageJumakFurniture", L"VillageFurniture");
		loadAtlas(L"main01_jumak_stove", L"VillageJumakStove", L"VillageStove");
		loadAtlas(L"main01_rocks_shrubs", L"VillageRocksAndShrubs", L"VillageRockShrub");
		loadAtlas(L"main01_trees", L"VillageTrees", L"VillageTree");

		// The map editor draws props below its grid in insertion order.
		std::stable_sort(props.begin(), props.end(), [](Actor* a, Actor* b) {
			return a->GetPos().y < b->GetPos().y;
		});
		for (auto* prop : props)
			scene.AddActor(prop);
	}

	void LoadTextures()
	{
		GET(ResMgr)->LoadTexture(L"Tile", L"Sprite\\Map\\tile.bmp", RGB(255, 0, 255));
		GET(ResMgr)->LoadTexture(L"Sword", L"Sprite\\Item\\Sword.bmp");
		GET(ResMgr)->LoadTexture(L"Arrow", L"Sprite\\Item\\Arrow.bmp", RGB(255, 0, 255));
		GET(ResMgr)->LoadTexture(L"Potion", L"Sprite\\UI\\Mp.bmp");
		GET(ResMgr)->LoadTexture(L"Player", L"Sprite\\Player\\player.bmp", RGB(255, 0, 255));

		GET(ResMgr)->LoadTexture(L"PlayerLowenIdle", L"Sprite\\Player\\lowen_idle_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerLowenWalk", L"Sprite\\Player\\lowen_walk_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerLowenPunch", L"Sprite\\Player\\lowen_punch_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerLowenBow", L"Sprite\\Player\\lowen_bow_a.bmp");

		GET(ResMgr)->LoadTexture(L"PlayerHariIdle", L"Sprite\\Player\\hari_idle_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerHariWalk", L"Sprite\\Player\\hari_walk_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerHariPunch", L"Sprite\\Player\\hari_punch_a.bmp");
		GET(ResMgr)->LoadTexture(L"PlayerHariBow", L"Sprite\\Player\\hari_bow_a.bmp");


		GET(ResMgr)->LoadTexture(L"StoreNcpIdle", L"Sprite\\Player\\lady001_idle.bmp");
		GET(ResMgr)->LoadTexture(L"StoreNcpMove", L"Sprite\\Player\\lady001_move.bmp");
		for (const wchar_t* motion : { L"idle", L"move", L"peck", L"hurt", L"death" })
		{
			const wstring key = wstring(L"chicken_") + motion;
			GET(ResMgr)->LoadTexture(key, L"Sprite\\Monster\\" + key + L"_a.bmp");
		}
		GET(ResMgr)->LoadTexture(L"MonsterHit", L"Sprite\\Effect\\MonsterHit.bmp", RGB(0, 0, 0));
		GET(ResMgr)->LoadTexture(L"PunchHit", L"Sprite\\Effect\\PunchHit.bmp", RGB(0, 0, 0));
		// UI
		GET(ResMgr)->LoadTexture(L"Start", L"Sprite\\UI\\Start.bmp");
		GET(ResMgr)->LoadTexture(L"Edit", L"Sprite\\UI\\Edit.bmp");
		GET(ResMgr)->LoadTexture(L"Exit", L"Sprite\\UI\\Exit.bmp");
		GET(ResMgr)->LoadTexture(L"RectBar", L"Sprite\\UI\\ui_hp_mp_bar_a.bmp");
		GET(ResMgr)->LoadTexture(L"MiniMap", L"Sprite\\UI\\ui_minimap_a.bmp");
		GET(ResMgr)->LoadTexture(L"MsgBox", L"Sprite\\UI\\ui_massage_box_a.bmp");
		GET(ResMgr)->LoadTexture(L"Inven", L"Sprite\\UI\\ui_inven_a.bmp");
		GET(ResMgr)->LoadTexture(L"InvenHeader", L"Sprite\\UI\\ui_inven_header_a.bmp");
		GET(ResMgr)->LoadTexture(L"Items", L"Sprite\\UI\\ui_items_a.bmp");
		GET(ResMgr)->LoadTexture(L"Shop", L"Sprite\\UI\\ui_shop_a.bmp");
		GET(ResMgr)->LoadTexture(L"ShopParts", L"Sprite\\UI\\ui_shop_parts_a.bmp");
		GET(ResMgr)->LoadTexture(L"MonsterUI", L"Sprite\\UI\\ui_monster_a.bmp");
		//Building
		GET(ResMgr)->LoadTexture(L"Tree", L"Sprite\\Map\\tree.bmp", RGB(255, 0, 255));
		GET(ResMgr)->LoadTexture(L"Tree01", L"Sprite\\Map\\tree_01.bmp", RGB(255, 0, 255));
	}

	void LoadSprites()
	{
		GET(ResMgr)->CreateSprite(L"TileO", GET(ResMgr)->GetTexture(L"Tile"), 0, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"TileX", GET(ResMgr)->GetTexture(L"Tile"), 32, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"Start_Off", GET(ResMgr)->GetTexture(L"Start"), 0, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"Start_On", GET(ResMgr)->GetTexture(L"Start"), 150, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"Edit_Off", GET(ResMgr)->GetTexture(L"Edit"), 0, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"Edit_On", GET(ResMgr)->GetTexture(L"Edit"), 150, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"Exit_Off", GET(ResMgr)->GetTexture(L"Exit"), 0, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"Exit_On", GET(ResMgr)->GetTexture(L"Exit"), 150, 0, 150, 150);
		GET(ResMgr)->CreateSprite(L"HpBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 0, 32 * 4, 32);
		GET(ResMgr)->CreateSprite(L"MpBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 1, 32 * 4, 32);
		GET(ResMgr)->CreateSprite(L"MoneyBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 2, 32 * 4, 32);
		GET(ResMgr)->CreateSprite(L"MiniMap", GET(ResMgr)->GetTexture(L"MiniMap"), 0, 0, 32 * 8, 32 * 8);
		GET(ResMgr)->CreateSprite(L"MsgBox", GET(ResMgr)->GetTexture(L"MsgBox"));
		GET(ResMgr)->CreateSprite(L"Inven", GET(ResMgr)->GetTexture(L"Inven"));
		GET(ResMgr)->CreateSprite(L"InvenHeader", GET(ResMgr)->GetTexture(L"InvenHeader"));

		// Items
		Texture* items = GET(ResMgr)->GetTexture(L"Items");
		GET(ResMgr)->CreateSprite(L"Ui_X", items, 0, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"UI_X_Press", items, 32, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"UI_Slot", items, 64, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"Items_Posion", items, 0, 32, 32, 32);
		GET(ResMgr)->CreateSprite(L"Items_MpPotion", items, 32, 32, 32, 32);
		GET(ResMgr)->CreateSprite(L"UI_Slot_Selected", items, 64, 32, 32, 32);

		GET(ResMgr)->CreateSprite(L"Shop", GET(ResMgr)->GetTexture(L"Shop"));
		Texture* shopParts = GET(ResMgr)->GetTexture(L"ShopParts");
		GET(ResMgr)->CreateSprite(L"ShopSelection", shopParts, 0, 0, 432, 72);
		GET(ResMgr)->CreateSprite(L"ShopBuy", shopParts, 0, 72, 144, 44);
		GET(ResMgr)->CreateSprite(L"ShopBuyPressed", shopParts, 144, 72, 144, 44);
		GET(ResMgr)->CreateSprite(L"ShopBuyDisabled", shopParts, 288, 72, 144, 44);
		GET(ResMgr)->CreateSprite(L"ShopCoin", shopParts, 0, 118, 24, 24);

		auto* monsterUI = GET(ResMgr)->GetTexture(L"MonsterUI");
		GET(ResMgr)->CreateSprite(L"MonsterHpTrack", monsterUI, 4, 2, 40, 5);
		GET(ResMgr)->CreateSprite(L"MonsterHpFill", monsterUI, 5, 10, 38, 3);
		GET(ResMgr)->CreateSprite(L"MonsterBossLeft", monsterUI, 4, 18, 11, 8);
		GET(ResMgr)->CreateSprite(L"MonsterBossRight", monsterUI, 33, 18, 11, 8);

		// 지형지물
		GET(ResMgr)->CreateSprite(L"TreeDead01", GET(ResMgr)->GetTexture(L"Tree"), 0, 0, 64, 64);
		GET(ResMgr)->CreateSprite(L"TreeDead02", GET(ResMgr)->GetTexture(L"Tree"), 0, 64, 64, 64);
		GET(ResMgr)->CreateSprite(L"TreeDead03", GET(ResMgr)->GetTexture(L"Tree"), 0, 64 * 2, 64, 64);
		GET(ResMgr)->CreateSprite(L"TreeDead04", GET(ResMgr)->GetTexture(L"Tree"), 0, 64 * 3, 64, 64);

		// 나무
		GET(ResMgr)->CreateSprite(L"Tree01", GET(ResMgr)->GetTexture(L"Tree01"), 0, 0, 32 * 4, 32 * 4);
	}

	void LoadPlayer()
	{
		const Vec2Int size = { 32 * 2, 32 * 2 };

		// IDLE
		CreateFlipbook(L"FB_IdleUp",      L"PlayerHariIdle",  size, 0, 4, 0, 0.8f);
		CreateFlipbook(L"FB_IdleDown",    L"PlayerHariIdle",  size, 0, 4, 1, 0.8f);
		CreateFlipbook(L"FB_IdleLeft",    L"PlayerHariIdle",  size, 0, 4, 2, 0.8f);
		CreateFlipbook(L"FB_IdleRight",   L"PlayerHariIdle",  size, 0, 4, 3, 0.8f);
		// MOVE
		CreateFlipbook(L"FB_MoveUp",      L"PlayerHariWalk",  size, 0, 7, 0, 0.8f);
		CreateFlipbook(L"FB_MoveDown",    L"PlayerHariWalk",  size, 0, 7, 1, 0.8f);
		CreateFlipbook(L"FB_MoveLeft",    L"PlayerHariWalk",  size, 0, 7, 2, 0.8f);
		CreateFlipbook(L"FB_MoveRight",   L"PlayerHariWalk",  size, 0, 7, 3, 0.8f);
		// SKILL
		CreateFlipbook(L"FB_AttackUp",    L"PlayerHariPunch", size, 0, 6, 0, 0.8f, false);
		CreateFlipbook(L"FB_AttackDown",  L"PlayerHariPunch", size, 0, 6, 1, 0.8f, false);
		CreateFlipbook(L"FB_AttackLeft",  L"PlayerHariPunch", size, 0, 6, 2, 0.8f, false);
		CreateFlipbook(L"FB_AttackRight", L"PlayerHariPunch", size, 0, 6, 3, 0.8f, false);
		// BOW
		CreateFlipbook(L"FB_BowUp",       L"PlayerHariBow",   size, 0, 6, 0, 0.8f, false);
		CreateFlipbook(L"FB_BowDown",     L"PlayerHariBow",   size, 0, 6, 1, 0.8f, false);
		CreateFlipbook(L"FB_BowLeft",     L"PlayerHariBow",   size, 0, 6, 2, 0.8f, false);
		CreateFlipbook(L"FB_BowRight",    L"PlayerHariBow",   size, 0, 6, 3, 0.8f, false);
	}

	void LoadNpc()
	{
		const Vec2Int size = { 64, 64 };

		// IDLE
		CreateFlipbook(L"FB_StoreNcpIdleUp",    L"StoreNcpIdle", size, 0, 6, 0, 0.5f);
		CreateFlipbook(L"FB_StoreNcpIdleDown",  L"StoreNcpIdle", size, 0, 6, 1, 0.5f);
		CreateFlipbook(L"FB_StoreNcpIdleLeft",  L"StoreNcpIdle", size, 0, 6, 2, 0.5f);
		CreateFlipbook(L"FB_StoreNcpIdleRight", L"StoreNcpIdle", size, 0, 6, 3, 0.5f);
		// MOVE
		CreateFlipbook(L"FB_StoreNcpMoveUp",    L"StoreNcpMove", size, 0, 6, 0, 0.5f);
		CreateFlipbook(L"FB_StoreNcpMoveDown",  L"StoreNcpMove", size, 0, 6, 1, 0.5f);
		CreateFlipbook(L"FB_StoreNcpMoveLeft",  L"StoreNcpMove", size, 0, 6, 2, 0.5f);
		CreateFlipbook(L"FB_StoreNcpMoveRight", L"StoreNcpMove", size, 0, 6, 3, 0.5f);
	}

	void LoadMonster()
	{
		// Each row is one direction. Durations follow the original Aseprite cels.
		auto load = [](const wstring& motion, bool loop, std::initializer_list<int32> milliseconds)
		{
			FlipbookInfo clip;
			clip.texture = GET(ResMgr)->GetTexture(L"chicken_" + motion);
			clip.size = { 64, 64 };
			clip.useAlpha = true;
			clip.end = static_cast<int32>(milliseconds.size()) - 1;
			clip.loop = loop;
			int32 elapsed = 0;
			for (int32 ms : milliseconds)
			{
				elapsed += ms;
				clip.frameEnds.push_back(elapsed / 1000.f);
			}
			clip.duration = clip.frameEnds.back();

			for (int32 row = 0; row < 4; ++row)
			{
				clip.line = row;
				clip.name = L"FB_chicken_" + motion + L"_" + std::to_wstring(row);
				GET(ResMgr)->CreateFlipbook(clip.name)->SetInfo(clip);
			}
		};

		load(L"idle",  true,  { 420, 210, 260, 230, 280, 160, 100, 340 });
		load(L"move",  true,  { 125, 125, 125, 125 });
		load(L"peck",  false, { 100, 130, 210, 60, 80, 90, 110, 220 });
		load(L"hurt",  false, { 50, 70, 90, 90 });
		load(L"death", false, { 110, 140, 90, 70, 100, 110, 140, 240 });
	}

	void LoadObjects()
	{
		const Vec2Int size = { 32 * 2, 32 * 2 };

		CreateFlipbook(L"FB_TreeDead", L"Tree", size, 0, 4, 0, 1.0f);
		CreateFlipbook(L"FB_TreeIdle", L"Tree", size, 1, 4, 0, 1.0f);
	}

	void LoadProjectiles()
	{
		const Vec2Int size = { 32, 32 };

		// MOVE
		CreateFlipbook(L"FB_ArrowUp",    L"Arrow", size, 0, 0, 3, 0.5f);
		CreateFlipbook(L"FB_ArrowDown",  L"Arrow", size, 0, 0, 0, 0.5f);
		CreateFlipbook(L"FB_ArrowLeft",  L"Arrow", size, 0, 0, 1, 0.5f);
		CreateFlipbook(L"FB_ArrowRight", L"Arrow", size, 0, 0, 2, 0.5f);
	}

	void LoadEffect()
	{
		CreateFlipbook(L"FB_Hit", L"MonsterHit", { 50, 47 }, 0, 5, 0, 0.42f, false);
		CreateFlipbook(L"FB_PunchHit", L"PunchHit", { 50, 47 }, 0, 5, 0, 0.42f, false);
	}
}
