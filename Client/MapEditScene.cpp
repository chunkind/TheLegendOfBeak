#include "pch.h"
#include "MapEditScene.h"
#include "ResMgr.h"
#include "SpriteActor.h"
#include "GameResources.h"
#include "InputMgr.h"
#include "TilemapActor.h"
#include "Tilemap.h"
#include "Component.h"
#include "CameraComponent.h"

MapEditScene::MapEditScene()
{
}

MapEditScene::~MapEditScene()
{
}

void MapEditScene::Init()
{
	GameResources::LoadVillage();
	GET(ResMgr)->LoadTexture(L"Tile", L"Sprite\\Map\\tile.bmp", RGB(255, 0, 255));

	GET(ResMgr)->CreateSprite(L"TileO", GET(ResMgr)->GetTexture(L"Tile"), 0, 0, 32, 32);
	GET(ResMgr)->CreateSprite(L"TileX", GET(ResMgr)->GetTexture(L"Tile"), 32, 0, 32, 32);

	LoadMap();

	Tilemap* tm = GET(ResMgr)->LoadTilemap(L"Tilemap_01", VillageMap::CollisionFile);
	tm->SetTileSize(VillageMap::CellSize);

	TilemapActor* ta = new TilemapActor();
	ta->SetShowDebug(true);
	ta->SetPos(Vec2{ 0, 0 });
	ta->SetLayer(LAYER_OBJECT);
	ta->SetTilemap(tm);

	AddActor(ta);

	Super::Init();
}

void MapEditScene::Update()
{
	const Vec2 previous = _pos;
	if (GET(InputMgr)->GetButton(KeyType::Up))
		_pos.y += 10;
	else if (GET(InputMgr)->GetButton(KeyType::Down))
		_pos.y -= 10;
	else if (GET(InputMgr)->GetButton(KeyType::Left))
		_pos.x += 10;
	else if (GET(InputMgr)->GetButton(KeyType::Right))
		_pos.x -= 10;
	else if (GET(InputMgr)->GetButton(KeyType::S))
	{
		GET(ResMgr)->SaveTilemap(L"Tilemap_01", VillageMap::CollisionFile);
	}
	else if (GET(InputMgr)->GetButton(KeyType::L))
	{
		GET(ResMgr)->LoadTilemap(L"Tilemap_01", VillageMap::CollisionFile);
	}

	const Vec2 delta = _pos - previous;
	for (auto* layer : _actors[LAYER_BACKGROUND])
		layer->SetPos(layer->GetPos() + delta);
	for (auto* tilemap : _actors[LAYER_OBJECT])
		tilemap->SetPos(_pos);

	Super::Update();
}

void MapEditScene::Render(HDC hdc)
{
	Super::Render(hdc);
}

void MapEditScene::LoadMap()
{
	auto* ground = new SpriteActor();
	ground->SetSprite(GET(ResMgr)->GetSprite(L"Stage01"));
	ground->SetCenterPos(false);
	ground->SetLayer(LAYER_BACKGROUND);
	AddActor(ground);
	GameResources::AddVillageObjects(*this, LAYER_BACKGROUND);
}