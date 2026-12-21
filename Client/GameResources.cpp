#include "pch.h"
#include "GameResources.h"
#include "AquariumArt.h"
#include "../Common/Aquarium.h"
#include "PlayerArt.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "Scene.h"
#include "SpriteActor.h"
#include "TownResident.h"
#include "../Common/ResidentHomes.h"
#include "RooftopResidents.h"
#include "HomeDoor.h"
#include "WaterShimmer.h"
#include "PlacementShadows.h"
#include "MapFloor.h"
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
	// Load shared textures, sprites and flipbooks. AddMap loads map-specific assets.
	// ResMgr returns the existing resource when a key is already registered,
	// so calling this more than once is safe.
	void LoadAll()
	{
		LoadTextures();
		LoadSprites();

		LoadPlayer();
		LoadNpc();
		LoadMonster();
		LoadProjectiles();
		LoadEffect();
	}

	VillageMap::PlacementOffset ClampOffset(VillageMap::Id map, const SpriteActor& prop,
		Vec2 origin, VillageMap::PlacementOffset offset)
	{
		// Some edge trees already extend outside the map. Preserve that much overhang, never more.
		constexpr int cell = VillageMap::CellSize;
		const RECT r = prop.GetBoundsAt(origin);
		auto limit = [](int delta, int start, int end, int count)
		{
			return std::clamp(delta, -(std::max)(0, start / cell), (std::max)(0, count - (end + cell - 1) / cell));
		};
		return { limit(offset.x, r.left, r.right, VillageMap::Columns(map)),
			limit(offset.y, r.top, r.bottom, VillageMap::Rows(map)) };
	}

	Vec2 OffsetPosition(Vec2 origin, VillageMap::PlacementOffset offset)
	{
		return { origin.x + offset.x * VillageMap::CellSize, origin.y + offset.y * VillageMap::CellSize };
	}

	SpriteActor* CreatePlacementCopy(VillageMap::Id map, SpriteActor& source, Vec2 origin,
		VillageMap::PlacementOffset shift, PlacementShadows* shadows)
	{
		// Only the appearance is copied. Animated doors and interactions belong to the original.
		auto* prop = new SpriteActor();
		prop->CopyAppearance(source);
		prop->SetPos(OffsetPosition(origin, ClampOffset(map, source, origin, shift)));
		if (shadows) shadows->BindCopy(*prop, source);
		return prop;
	}

	MapLayers AddMap(Scene& scene, VillageMap::Id map, PropIndex* editor, const VillageMap::FloorTiles* draft)
	{
		const auto& config = VillageMap::Map(map);
		const auto prefix = std::format(L"Map_{}_", map);
		auto* resources = GET(ResMgr);
		auto addLayer = [&](const wstring& key, const wstring& file, LAYER_TYPE target)
		{
			auto* texture = resources->LoadTexture(key, config.SpritePath(file));
			auto* actor = new SpriteActor();
			actor->SetSprite(resources->CreateSprite(key, texture));
			actor->SetCenterPos(false);
			actor->SetAlpha(VillageMap::IsInterior(map));
			actor->SetLayer(target);
			scene.AddActor(actor);
			return actor->GetSprite();
		};
		// Only the blue house needs a separate background without its painted door.
		const bool blueHouse = map == VillageMap::BlueHouseId;
		auto* ground = blueHouse
			? addLayer(L"HeroHomeDoorBase", L"hero_home_door_base_a.bmp", LAYER_BACKGROUND)
			: addLayer(prefix + L"Ground", config.background, LAYER_BACKGROUND);

		VillageMap::FloorTiles tiles;
		VillageMap::DrawOrders orders;
		VillageMap::PlacementLayout layout;
		struct Template { SpriteActor* prop; Vec2 origin; };
		std::map<VillageMap::DrawOrderKey, Template> originals;
		if (!editor)
		{
			try { orders = VillageMap::ReadDrawOrders(map); }
			catch (const std::exception& error)
			{
				// A broken optional file should not prevent entering a playable map.
				::OutputDebugStringA(error.what());
			}
			try { tiles = VillageMap::ReadFloorTiles(map); }
			catch (const std::exception& error) { ::OutputDebugStringA(error.what()); }
			try { layout = VillageMap::ReadPlacementLayout(map); }
			catch (const std::exception& error) { ::OutputDebugStringA(error.what()); }
		}
		// Keep ripples, animated doors, shadows and props above the new floor.
		MapFloor* floor = nullptr;
		if (ground && (draft || !tiles.empty()))
		{
			floor = new MapFloor(map, *ground, std::move(tiles), draft);
			scene.AddActor(floor);
		}
		if (!editor && ground && !VillageMap::IsBuildingMap(map))
			scene.AddActor(new WaterShimmer(*ground, floor));
		if (blueHouse || map == VillageMap::HeroHomeId)
			scene.AddActor(new HomeDoor(HomeDoor::Kind::Inside, { 304.f, 336.f }));
		else if (!editor && map == VillageMap::OldHouseRoofId)
			scene.AddActor(new HomeDoor(HomeDoor::Kind::RoofOutside, { 560.f, 256.f }));
		PlacementShadows* shadows = nullptr;
		if (ground && !VillageMap::IsBuildingMap(map) &&
			(floor || !layout.offsets.empty() || !layout.removed.empty() || !layout.added.empty()))
		{
			shadows = new PlacementShadows(map, *ground, floor);
			scene.AddActor(shadows);
		}
		auto applyOverrides = [&](SpriteActor* prop, const VillageMap::DrawOrderKey& key)
		{
			if (auto it = orders.find(key); it != orders.end())
				prop->SetDrawOrder(it->second);
			const auto& [sheet, row] = key;

			VillageMap::PlacementOffset offset;
			if (map == VillageMap::HeroHomeId && sheet == L"hero_home_bed" && row == 0)
				offset = VillageMap::BedOffset();
			else if (map == VillageMap::HeroHomeId && sheet == L"hill_aquarium" && row == 0)
				offset = Aquarium::Offset();
			else if (auto it = layout.offsets.find(key); it != layout.offsets.end())
				offset = ClampOffset(map, *prop, prop->GetPos(), it->second);
			prop->SetPos(OffsetPosition(prop->GetPos(), offset));
		};
		auto bindPlacement = [&](SpriteActor* prop, const std::wstring& sheet, unsigned row, int u, int v)
		{
			if (shadows) shadows->Bind(*prop, sheet, u, v);
			const VillageMap::DrawOrderKey key{ sheet, row };
			if (editor)
			{
				editor->emplace(prop, key);
				return;
			}
			if (!layout.added.empty()) originals.emplace(key, Template{ prop, prop->GetPos() });
			prop->SetPlacementHidden(layout.removed.contains(key));
			applyOverrides(prop, key);
		};

		RooftopResidents* streetView = nullptr;
		vector<SpriteActor*> props;
		auto place = [&](Sprite* sprite, float cellX, int cellY, Vec2Int pivot, bool alpha,
			SpriteActor* prop = nullptr)
		{
			if (!prop) prop = new SpriteActor();
			prop->SetSprite(sprite);
			prop->SetPivot(pivot);
			prop->SetAlpha(alpha);
			prop->SetLayer(LAYER_OBJECT);
			prop->SetPos({ (cellX + 0.5f) * GPixcelWidth, (cellY + 0.5f) * GPixcelHeight });
			props.push_back(prop);
			return prop;
		};

		// Wait for the first server snapshot so entering at night never flashes a daytime crowd.
		auto addResident = [&](uint32 id, int column, Vec2Int cell, Vec2Int pivot)
		{
			auto* resident = new TownResident(id, column, cell, pivot);
			resident->SetLayer(LAYER_OBJECT);
			resident->SetPlacementHidden(!editor);
			props.push_back(resident);
		};

		// The order in Maps.txt breaks ties between props anchored on the same row.
		for (const auto& art : config.layers)
		{
			if (art.kind == "foreground")
				continue;

			// Maps sharing a physical atlas also share its texture and sprite rectangles.
			const auto& key = art.spritePath;
			std::ifstream placements(config.PlacementFile(art.name).c_str());
			if (!placements)
				continue;

			auto* sheet = resources->LoadTexture(key, art.spritePath);
			const auto size = sheet->GetSize();
			unsigned placement = 0;
			if (art.kind == "lanterns")
			{
				constexpr int frameWidth = 40;
				int x, y, frame;
				while (placements >> x >> y >> frame)
				{
					const auto id = placement++;
					if (x < 0 || x >= VillageMap::Width || y < 0 || y >= VillageMap::Height || frame < 0 || frame >= size.x / frameWidth)
						continue;

					auto* sprite = resources->CreateSprite(std::format(L"{}_Lamp_{}", key, frame),
						sheet, frame * frameWidth, 0, frameWidth, size.y);
					auto* lamp = place(sprite, static_cast<float>(x), y, { frameWidth / 2, size.y - GPixcelHeight / 2 }, false);
					bindPlacement(lamp, art.name, id, frame * frameWidth, 0);
				}
				continue;
			}

			// Atlas rectangles can have pivots outside the visible map (border trees).
			float cellX;
			int cellY, x, y, w, h, pivotX, pivotY;
			const bool residents = map == VillageMap::Neuti95Id && art.name == L"neuti95_people";
			while (placements >> cellX >> cellY >> x >> y >> w >> h >> pivotX >> pivotY)
			{
				const uint32 id = placement++;
				if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > size.x - w || y > size.y - h)
					continue;

				// Identify the original gate and house by their shared atlas rectangles, independent of map position.
				const Vec2 anchor{ (cellX + 0.5f) * GPixcelWidth, (cellY + 0.5f) * GPixcelHeight };
				if (!editor && VillageMap::HasYardGate(map) && art.name == L"neuti95_props" &&
					x == 128 && y == 256 && w == 96 && h == 64)
				{
					auto* gate = new HomeDoor(HomeDoor::Kind::Gate, anchor);
					bindPlacement(gate, art.name, id, x, y);
					props.push_back(gate);
					continue;
				}

				// Use the same portrait in the map editor. The original column identifies the pose.
				if (residents && id < VillageMap::FirstSchoolResident && x / 32 < VillageMap::FirstSchoolColumn)
				{
					if (id == VillageMap::GicheolId && VillageMap::HasMap(VillageMap::ArcadeId))
						continue;
					addResident(id, x / 32, { static_cast<int>(cellX), cellY }, { pivotX, pivotY });
					continue;
				}

				// The sleeper reuses the pillow and quilt from the bed sprite.
				const auto spriteKey = map == VillageMap::HeroHomeId && art.name == L"hero_home_bed"
					? L"HeroHomeBed" : std::format(L"{}_{}_{}_{}_{}", key, x, y, w, h);
				auto* sprite = resources->CreateSprite(spriteKey, sheet, x, y, w, h);
				// The first placement in hill_roofroom is the original window. Its
				// anchor and sort order can be changed in the editor like other props.
				const bool window = !editor && map == VillageMap::HeroHomeId &&
					art.name == L"hill_roofroom" && id == 0 && w == 160 && h == 64;
				if (window)
					streetView = new RooftopResidents(map);
				SpriteActor* animated = window ? streetView : nullptr;
				if (!editor && map == VillageMap::HeroHomeId && art.name == L"hill_aquarium" && id == 0)
					animated = new AquariumArt::Cabinet();
				auto* prop = place(sprite, cellX, cellY, { pivotX, pivotY }, true, animated);
				bindPlacement(prop, art.name, id, x, y);
				// Same sort anchor as the house so its door stays behind every closer actor.
				if (!editor && map == VillageMap::HillVillageId && !prop->IsPlacementHidden() &&
					art.name == L"neuti95_buildings" && x == 0 && y == 416 && w == 224 && h == 192)
				{
					auto* door = new HomeDoor(HomeDoor::Kind::Outside, prop->GetPos());
					door->SetDrawOrder(prop->GetDrawOrder());
					props.push_back(door);
				}
			}
		}

		// In the editor the residents stay on their starting cells. In play the server sends steps.
		for (const auto& person : config.residents)
		{
			const auto& home = person.stops.front();
			addResident(person.id, person.column, { home.x, home.y }, { 16, 48 });
		}

		// Reuse the street cast indoors. Neuti frames are keyed by ID, hill frames by patrol column.
		if (!editor && VillageMap::IsNeighborHome(map))
		{
			for (uint32 id = 0; id < VillageMap::FirstSchoolResident; ++id)
				if (ResidentHomes::House(id) == map)
					addResident(id, 0, {}, { 16, 48 });
			for (const auto& person : VillageMap::Map(VillageMap::HillVillageId).residents)
				if (ResidentHomes::House(person.id) == map)
					addResident(person.id, person.column, {}, { 16, 48 });
		}

		// Keep the booth behind its counter and place the boy on top of the racing stool.
		if (VillageMap::IsArcade(map))
		{
			resources->LoadTexture(L"ArcadeRps", L"Sprite\\UI\\Arcade\\ui_rps_a.bmp");
			for (const auto* cue : { L"RpsStart", L"RpsRoll", L"RpsWin", L"RpsDraw", L"RpsLose" })
				resources->LoadSound(cue, std::format(L"Sound\\Arcade\\{}.wav", cue));

			const bool hill = map == VillageMap::HillArcadeId;
			Sprite *owner, *boy, *portrait;
			if (hill)
			{
				auto* cast = resources->LoadTexture(L"HillArcadePeople", VillageMap::Art::HillArcade);
				owner = resources->CreateSprite(L"HillArcadeOwner", cast, 0, 0, 32, 64);
				boy = resources->CreateSprite(L"HillArcadeBoy", cast, 32, 0, 32, 64);
				portrait = resources->CreateSprite(L"HillArcadePortrait", cast, 64, 0, 32, 64);
			}
			else
			{
				owner = resources->CreateSprite(L"ArcadeOwner",
					resources->LoadTexture(L"ArcadeOwner", VillageMap::Art::ArcadeOwner));
				boy = resources->CreateSprite(L"ArcadeBoy",
					resources->LoadTexture(L"ArcadeBoy", VillageMap::Art::ArcadeBoy));
				auto* cast = resources->LoadTexture(L"NeutiCast", VillageMap::Art::Town);
				portrait = resources->CreateSprite(L"ArcadeBoyPortrait", cast,
					VillageMap::GicheolId * 32, 0, 32, 64);
			}

			auto* clerk = new TownResident(hill ? VillageMap::HillArcadeOwnerId : VillageMap::ArcadeOwnerId,
				{ VillageMap::ArcadeOwnerX, VillageMap::ArcadeOwnerY }, { 16, 48 }, owner, owner);
			auto* gamer = new TownResident(hill ? VillageMap::HillArcadeBoyId : VillageMap::GicheolId,
				{ VillageMap::ArcadeSeatX, VillageMap::ArcadeSeatY }, { 16, 69 }, boy, portrait);
			for (auto* person : { clerk, gamer })
			{
				person->SetLayer(LAYER_OBJECT);
				props.push_back(person);
			}
		}

		for (const auto& [key, addition] : layout.added)
		{
			const auto it = originals.find({ key.first, addition.source });
			if (it == originals.end()) continue;
			const auto& source = it->second;
			auto* prop = CreatePlacementCopy(map, *source.prop, source.origin, addition.shift, shadows);
			applyOverrides(prop, key);
			props.push_back(prop);
		}

		// Scene sorts by priority and current Y. Keep original sheet order to break ties after a move.
		for (auto* prop : props)
			scene.AddActor(prop);

		for (const auto& art : config.layers)
		{
			if (art.kind == "foreground")
				addLayer(prefix + L"Foreground_" + art.name, art.name + L".bmp",
					LAYER_FOREGROUND);
		}
		if (!editor && map == VillageMap::OldHouseRoofId)
		{
			streetView = new RooftopResidents(map);
			scene.AddActor(streetView);
		}
		return { floor, shadows, streetView };
	}

	void LoadTextures()
	{
		GET(ResMgr)->LoadTexture(L"Arrow", L"Sprite\\Item\\Weapons\\Arrow.bmp", RGB(255, 0, 255));

		for (auto character : PlayerArt::Characters)
		{
			const auto& art = PlayerArt::For(character);
			auto* resources = GET(ResMgr);
			resources->LoadTexture(art.Key(L"Idle"), art.Sheet(L"idle"));
			resources->LoadTexture(art.Key(L"Walk"), art.Sheet(L"walk"));
			resources->LoadTexture(art.Key(L"Punch"), art.Sheet(L"punch"));
			resources->LoadTexture(art.Key(L"Bow"), art.Sheet(L"bow"));
			resources->LoadTexture(art.Key(L"Gear"), art.Sheet(L"gear"));
			resources->LoadTexture(art.Key(L"Clothes"), art.Sheet(art.clothes));
			resources->LoadTexture(art.Key(L"Icons"), art.icons);
		}

		for (const wchar_t* motion : { L"idle", L"move", L"peck", L"hurt", L"death" })
		{
			const wstring key = wstring(L"chicken_") + motion;
			GET(ResMgr)->LoadTexture(key, L"Sprite\\Monster\\Chicken\\" + key + L"_a.bmp");
		}
		GET(ResMgr)->LoadTexture(L"MonsterHit", L"Sprite\\Effect\\Hit\\MonsterHit.bmp", RGB(0, 0, 0));
		GET(ResMgr)->LoadTexture(L"PunchHit", L"Sprite\\Effect\\Hit\\PunchHit.bmp", RGB(0, 0, 0));
		// UI
		GET(ResMgr)->LoadTexture(L"RectBar", L"Sprite\\UI\\HUD\\ui_hp_mp_bar_a.bmp");
		GET(ResMgr)->LoadTexture(L"MiniMap", L"Sprite\\UI\\HUD\\ui_minimap_a.bmp");
		GET(ResMgr)->LoadTexture(L"MsgBox", L"Sprite\\UI\\Dialogue\\ui_massage_box_a.bmp");
		GET(ResMgr)->LoadTexture(L"Inven", L"Sprite\\UI\\Inventory\\ui_inven_a.bmp");
		GET(ResMgr)->LoadTexture(L"InvenHeader", L"Sprite\\UI\\Inventory\\ui_inven_header_a.bmp");
		GET(ResMgr)->LoadTexture(L"Items", L"Sprite\\UI\\Inventory\\ui_items_a.bmp");
		GET(ResMgr)->LoadTexture(L"QuickAttacks", L"Sprite\\UI\\Skills\\ui_quick_attacks_a.bmp");
		GET(ResMgr)->LoadTexture(L"SkillIcons", L"Sprite\\UI\\Skills\\ui_skills_a.bmp");
		GET(ResMgr)->LoadTexture(L"Equipment", L"Sprite\\UI\\Equipment\\ui_equipment_a.bmp");
		GET(ResMgr)->LoadTexture(L"FishJournal", L"Sprite\\UI\\Fishing\\fish_journal.bmp");
		GET(ResMgr)->LoadTexture(L"Aquarium", L"Sprite\\UI\\Fishing\\aquarium.bmp");
		GET(ResMgr)->LoadTexture(L"Shop", L"Sprite\\UI\\Shop\\ui_shop_a.bmp");
		GET(ResMgr)->LoadTexture(L"ShopParts", L"Sprite\\UI\\Shop\\ui_shop_parts_a.bmp");
		GET(ResMgr)->LoadTexture(L"MonsterUI", L"Sprite\\UI\\HUD\\ui_monster_a.bmp");
	}

	void LoadSprites()
	{
		GET(ResMgr)->CreateSprite(L"HpBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 0, 32 * 4, 32);
		GET(ResMgr)->CreateSprite(L"MpBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 1, 32 * 4, 32);
		GET(ResMgr)->CreateSprite(L"MoneyBar", GET(ResMgr)->GetTexture(L"RectBar"), 0, 32 * 2, 32 * 4, 32);
		// Reuse the parchment counter without its coin.
		GET(ResMgr)->CreateSprite(L"ExperienceBar", GET(ResMgr)->GetTexture(L"RectBar"), 20, 64, 104, 32);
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

		auto* skills = GET(ResMgr)->GetTexture(L"SkillIcons");
		constexpr const wchar_t* icons[]{ L"SkillHeal", L"SkillPunch", L"SkillShot", L"SkillDodge", L"SkillLock" };
		for (int i = 0; i < std::size(icons); ++i)
			GET(ResMgr)->CreateSprite(icons[i], skills, i * 32, 0, 32, 32);

		auto* attacks = GET(ResMgr)->GetTexture(L"QuickAttacks");
		GET(ResMgr)->CreateSprite(L"QuickFist", attacks, 0, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"QuickGloves", attacks, 32, 0, 32, 32);
		GET(ResMgr)->CreateSprite(L"QuickBow", attacks, 64, 0, 32, 32);
		auto* gear = GET(ResMgr)->GetTexture(L"Equipment");
		for (int i = 0; i < PlayerArt::ClothesStart; ++i)
			GET(ResMgr)->CreateSprite(PlayerArt::Woodi.gear[i].icon, gear, i * 32, 0, 32, 32);
		for (auto character : PlayerArt::Characters)
		{
			const auto& art = PlayerArt::For(character);
			auto* clothes = GET(ResMgr)->GetTexture(art.Key(L"Icons"));
			for (int i = PlayerArt::ClothesStart; i < std::ssize(art.gear); ++i)
				GET(ResMgr)->CreateSprite(art.gear[i].icon, clothes, (i - PlayerArt::ClothesStart) * 32, 0, 32, 32);
		}

		auto* monsterUI = GET(ResMgr)->GetTexture(L"MonsterUI");
		GET(ResMgr)->CreateSprite(L"MonsterHpTrack", monsterUI, 4, 2, 40, 5);
		GET(ResMgr)->CreateSprite(L"MonsterHpFill", monsterUI, 5, 10, 38, 3);
		GET(ResMgr)->CreateSprite(L"MonsterBossLeft", monsterUI, 4, 18, 11, 8);
		GET(ResMgr)->CreateSprite(L"MonsterBossRight", monsterUI, 33, 18, 11, 8);
	}

	void LoadPlayer()
	{
		// The player sheets store per-pixel alpha for both local and remote players.
		// Each item's four rows contain idle, walk, punch and bow frames in that order.
		int32 column = 0;
		auto load = [&column](const wstring& prefix, const wstring& texture, int32 lastFrame, bool loop)
		{
			FlipbookInfo clip;
			clip.texture = GET(ResMgr)->GetTexture(texture);
			clip.size = { 64, 64 };
			clip.end = lastFrame;
			clip.layerStart = column;
			column += lastFrame + 1;
			clip.duration = 0.8f;
			clip.loop = loop;
			clip.useAlpha = true;
			for (const wchar_t* direction : { L"Up", L"Down", L"Left", L"Right" })
			{
				clip.name = prefix + direction;
				GET(ResMgr)->CreateFlipbook(clip.name)->SetInfo(clip);
				++clip.line;
			}
		};

		for (auto character : PlayerArt::Characters)
		{
			const auto& art = PlayerArt::For(character);
			column = 0;
			load(art.Key(L"FB_Idle"),   art.Key(L"Idle"),  4, true);
			load(art.Key(L"FB_Move"),   art.Key(L"Walk"),  7, true);
			load(art.Key(L"FB_Attack"), art.Key(L"Punch"), 6, false);
			load(art.Key(L"FB_Bow"),    art.Key(L"Bow"),   6, false);
		}
	}

	void LoadNpc()
	{
		const wchar_t* directions[] = { L"Up", L"Down", L"Left", L"Right" };
		auto loadShop = [&](const wstring& key, const wchar_t* file)
		{
			GET(ResMgr)->LoadTexture(key, file);
			for (int row = 0; row < 4; ++row)
			{
				const auto dir = directions[row];
				CreateFlipbook(std::format(L"FB_{}Idle{}", key, dir), key, { 32, 64 }, 0, 11, row, 2.4f);
				CreateFlipbook(std::format(L"FB_{}Move{}", key, dir), key, { 32, 64 }, 0, 3, row + 4, 0.7f);
			}
		};
		loadShop(L"NeutiShop", VillageMap::Art::Shop);
		if (VillageMap::HasMap(VillageMap::HillMarketId))
			loadShop(L"HillCashier", VillageMap::Art::HillCashier);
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
