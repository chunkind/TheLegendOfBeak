#include "pch.h"
#include "GameScene.h"
#include "Utils.h"
#include "InputMgr.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Sprite.h"
#include "Actor.h"
#include "SpriteActor.h"
#include "TownResident.h"
#include "HomeDoor.h"
#include "Player.h"
#include "UI.h"
#include "TilemapActor.h"
#include "Tilemap.h"
#include "SoundMgr.h"
#include "Monster.h"
#include "SceneMgr.h"
#include "RectBar.h"
#include "Core.h"
#include "MiniMap.h"
#include "StoreNcp.h"
#include "GameResources.h"
#include "MyPlayer.h"
#include "EventTrigger.h"
#include "ShopUI.h"
#include "Inven.h"
#include "TopPanel.h"
#include "Button.h"

GameScene::GameScene()
{

}

GameScene::~GameScene()
{
}

void GameScene::PreLoad(HWND hwnd)
{

	GET(TimeMgr)->Init();
	GET(InputMgr)->Init(hwnd);
	GET(SceneMgr)->Init();

	GET(SoundMgr)->Init(hwnd);

	GET(NetMgr)->Init();
}

void GameScene::Init()
{
	PreLoad(GET(Core)->GetHwnd());

	// Load resources (textures, sprites, flipbooks, sounds)
	GameResources::LoadAll();

	// 씬에 오브잭트 추가
	LoadMap(VillageMap::Data().startMap);
	LoadUI();

	// BeginPlay 실행
	Super::Init();
}

MyPlayer* GameScene::QuickSlotPlayer() const
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || !player->CanUseQuickSlots() || _menu.IsOpen() || _dialogue.HasSpeaker() || _arcade.IsOpen())
		return nullptr;
	return player;
}

void GameScene::Update()
{
	// Consume the closing key for the full frame as well. Esc must not also open the menu.
	auto action = GameMenuUI::Action::Consume;
	if (_arcade.IsOpen())
	{
		auto* player = GET(SceneMgr)->GetMyPlayer();
		if (!player || player->info.hp() <= 0 || player->info.state() != IDLE ||
			!ArcadeRps::CanPlay(_mapId, player->GetCellPos()))
			_arcade.Close();
		else
			_arcade.Update();
	}
	else if (_dialogue.HasSpeaker())
		_dialogue.Update();
	else
		action = _menu.Update();
	if (action == GameMenuUI::Action::MainMenu)
	{
		GET(SceneMgr)->ChangeScene(SceneType::MenuScene);
		return;
	}
	if (action == GameMenuUI::Action::Quit)
	{
		::PostMessageW(GET(Core)->GetHwnd(), WM_CLOSE, 0, 0);
		return;
	}

	// Keep the world and the connection live while a modal owns input.
	GET(InputMgr)->SetCaptured(action == GameMenuUI::Action::Consume);
	_quickSlots.Update(action == GameMenuUI::Action::Pass ? QuickSlotPlayer() : nullptr);
	Super::Update();
	GET(InputMgr)->SetCaptured(false);

	TickMonsterSpawn();

	GET(NetMgr)->Update();
}

void GameScene::Render(HDC hdc)
{
	if (VillageMap::IsInterior(_mapId))
	{
		const RECT screen{ 0, 0, GWinSizeX, GWinSizeY };
		const COLORREF previous = ::SetDCBrushColor(hdc, RGB(34, 30, 40));
		::FillRect(hdc, &screen, (HBRUSH)::GetStockObject(DC_BRUSH));
		::SetDCBrushColor(hdc, previous);
	}

	RenderWorld(hdc);
	if (_arcade.IsOpen())
	{
		_arcade.Render(hdc);
		if (auto* money = dynamic_cast<RectBar*>(GetUIByName("MnBar")); money && money->IsVisible())
			money->RenderBalance(hdc, _arcade.DisplayedMoney());
		return;
	}
	if (isDebugger)
		RenderDebugger(hdc);

	if (_mapId == VillageMap::HeroHomeId)
		RenderBedHint(hdc);
	else if (!_door || !_door->IsMoving())
		RenderTravelHint(hdc);
	RenderMonsterReward(hdc);
	auto* owner = QuickSlotPlayer();
	if (owner) _quickSlots.Render(hdc, *owner);
	RenderUI(hdc);
	if (owner) _quickSlots.RenderDrag(hdc, *owner);
	RenderInteraction(hdc);
	_menu.Render(hdc);
	if (_progressUnavailable || _quickSlots.SaveUnavailable())
	{
		const auto text = !_progressUnavailable ? L"퀵슬롯 저장 불가" :
			_quickSlots.SaveUnavailable() ? L"자동 저장 불가" : L"캐릭터 저장 불가";
		Utils::DrawRectAlpha(hdc, { 98.f, 158.f }, 144, 26, RGB(34,30,40), 222);
		const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
		Utils::DrawText(hdc, { 98.f, 149.f }, text, true, 15, RGB(255,190,148));
		::SetTextAlign(hdc, align);
	}
}

GameScene::Interaction GameScene::NearbyInteraction(MyPlayer& player)
{
	const auto here = player.GetCellPos();
	if (ArcadeRps::CanPlay(_mapId, here))
		return { nullptr, nullptr, { here.x, here.y - 1 }, true };
	const auto& map = VillageMap::Map(_mapId);
	const Vec2Int counter{ map.merchantX, map.merchantY };
	// All customer positions address the same server event. Face across the counter.
	if (map.AtCounter(here.x, here.y))
	{
		if (auto* shop = GetEventAt({ map.merchantX, map.MerchantEventY() }))
			return { nullptr, shop, { here.x, map.merchantY } };
	}
	if (_residents.empty())
		return {};

	Interaction best;
	int bestScore = 3;
	const auto front = player.GetFrontCellPos();
	auto consider = [&](Interaction candidate) {
		const int dx = abs(candidate.cell.x - here.x), dy = abs(candidate.cell.y - here.y);
		if ((std::max)(dx, dy) != 1)
			return;
		const int score = front == candidate.cell ? 0 : dx + dy;
		if (score < bestScore)
		{
			best = candidate;
			bestScore = score;
		}
	};
	for (const auto& entry : _residents)
	{
		auto* r = entry.second;
		if (r->GetId() == VillageMap::ArcadeOwnerId)
		{
			// Speak across the counter from any of the three cells in front of the clerk.
			if (here.y == VillageMap::ArcadeAisleY && abs(here.x - VillageMap::ArcadeOwnerX) <= 1)
				return { r, nullptr, { here.x, VillageMap::ArcadeOwnerY } };
		}
		else if (r->CanTalk())
			consider({ r, nullptr, r->TalkCell(here) });
	}
	if (map.merchantX >= 0)
	{
		if (auto* shop = GetEventAt({ map.merchantX, map.MerchantEventY() }))
			consider({ nullptr, shop, counter });
	}
	return best;
}

bool GameScene::TryInteract(MyPlayer& player)
{
	if (_menu.IsOpen() || _dialogue.HasSpeaker() || _arcade.IsOpen())
		return true;
	const auto target = NearbyInteraction(player);
	if (!target.resident && !target.shop && !target.machine)
		return false;

	// Report a turn as an idle step, never as an attack or a shop event.
	const auto dir = player.GetLookAtDir(target.cell);
	const bool update = dir != player.info.dir() || player.info.state() == MOVE;
	player.SetDir(dir);
	player.SetState(IDLE);
	if (update)
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(player.GetCellPos()));

	if (target.machine)
		_arcade.Open();
	else if (target.shop)
	{
		target.shop->SetOpener(&player);
		target.shop->StartEvent();
		player.SetState(EVENT);
	}
	else
		_dialogue.Start(*target.resident);
	return true;
}

void GameScene::RenderInteraction(HDC dc)
{
	if ((_residents.empty() && !VillageMap::IsShopInterior(_mapId)) || _menu.IsOpen())
		return;
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.hp() <= 0 || (player->info.state() != IDLE && player->info.state() != MOVE))
		return;

	Interaction nearby;
	if (!_dialogue.HasSpeaker())
		nearby = NearbyInteraction(*player);
	if (nearby.machine)
		ArcadeRps::RenderHint(dc);
	else
		_dialogue.Render(dc, nearby.resident, nearby.shop != nullptr);
}

void GameScene::Handle_S_SkillState(const Protocol::S_SkillState& pkt, const std::wstring& bindingsPath)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || pkt.ranks_size() != Skills::Count || pkt.remaining_ms_size() != Skills::Count)
		return;

	player->SyncSkills(pkt);
	_progressUnavailable = pkt.save_unavailable();
	// Validate saved bindings against confirmed ranks once, never against the
	// defaults at spawn or on every cast, purchase or map transfer.
	if (!_bindingsLoaded)
	{
		_quickSlots.LoadBindings(_progressUnavailable ? std::wstring{} : bindingsPath, *player);
		_bindingsLoaded = true;
	}
}

void GameScene::Handle_S_MonsterReward(const Protocol::S_MonsterReward& pkt)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.objectid() != pkt.player_id() ||
		pkt.experience() < player->GetExperience() || pkt.money() < player->info.money())
		return;

	const uint32 experience = pkt.experience() - player->GetExperience();
	const int32 money = pkt.money() - player->info.money();
	if (!experience && !money)
		return;

	const auto previousLevel = player->GetLevel();
	player->SetExperience(pkt.experience());
	player->info.set_money(pkt.money());

	// Combine rapid kills into one short notice. Only the server changes the totals.
	const auto now = ::GetTickCount64();
	if (now >= _rewardUntil)
	{
		_rewardExperience = 0;
		_rewardMoney = 0;
		_rewardLevel = 0;
		_levelsGained = 0;
	}
	_rewardExperience += experience;
	_rewardMoney += money;
	if (player->GetLevel() > previousLevel)
	{
		_levelsGained += player->GetLevel() - previousLevel;
		_rewardLevel = player->GetLevel();
	}
	_rewardUntil = now + (_rewardLevel ? 2400 : 1800);
}

void GameScene::RenderMonsterReward(HDC hdc)
{
	if (::GetTickCount64() >= _rewardUntil)
		return;

	constexpr float center = GWinSizeX / 2.f;
	const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
	const float rewardY = _rewardLevel ? 75.f : 21.f;
	if (_rewardLevel)
	{
		Utils::DrawRectAlpha(hdc, { center, 59.f }, 364, 86, RGB(34, 30, 40), 235);
		Utils::DrawRectBorder(hdc, { center, 59.f }, 364, 86, RGB(235, 184, 95));
		Utils::DrawText(hdc, { center, 20.f }, std::format(L"레벨 업!   Lv.{}", _rewardLevel),
			true, 19, RGB(255, 222, 129));
		const auto gain = PlayerStats::PerLevel;
		Utils::DrawText(hdc, { center - 138, 49.f }, std::format(L"체력 +{}", gain.maxHp * _levelsGained),
			true, 15, RGB(255, 161, 145));
		Utils::DrawText(hdc, { center - 58, 49.f }, std::format(L"마나 +{}", gain.maxMp * _levelsGained),
			true, 15, RGB(144, 199, 255));
		Utils::DrawText(hdc, { center + 21, 49.f }, std::format(L"공격력 +{}", gain.attack * _levelsGained),
			true, 15, RGB(255, 234, 193));
		Utils::DrawText(hdc, { center + 119, 49.f }, std::format(L"스킬 포인트 +{}", _levelsGained),
			true, 15, RGB(132, 227, 210));
	}
	else
		Utils::DrawRectAlpha(hdc, { center, 32.f }, 192, 32, RGB(34, 30, 40), 224);
	Utils::DrawText(hdc, { center - 36, rewardY }, std::format(L"경험치 +{}", _rewardExperience),
		true, 16, RGB(172, 238, 182));
	Utils::DrawText(hdc, { center + 52, rewardY }, std::format(L"+{}원", _rewardMoney),
		true, 16, RGB(255, 215, 104));
	::SetTextAlign(hdc, align);
}

void GameScene::RenderBedHint(HDC hdc)
{
	if (::GetTickCount64() < _reviveUntil)
	{
		constexpr float x = GWinSizeX / 2.f;
		const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
		const int width = _reviveExperienceLost ? 252 : 196;
		Utils::DrawRectAlpha(hdc, { x, 32.f }, width, 32, RGB(34, 30, 40), 235);
		Utils::DrawRectBorder(hdc, { x, 32.f }, width, 32, RGB(235, 184, 95));
		const float labelX = _reviveExperienceLost ? x - 44.f : x;
		Utils::DrawText(hdc, { labelX, 21.f }, L"집에서 부활했어요", true, 16, RGB(255, 234, 193));
		if (_reviveExperienceLost)
			Utils::DrawText(hdc, { x + 70.f, 21.f }, std::format(L"경험치 -{}", _reviveExperienceLost),
				true, 16, RGB(255, 161, 145));
		::SetTextAlign(hdc, align);
	}

	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.state() != IDLE)
		return;

	const auto& info = player->info;
	const bool resting = info.resting();
	if (!resting && !VillageMap::IsBedside(info.map_id(), info.posx(), info.posy()))
		return;

	constexpr float center = GWinSizeX / 2.f;
	const float top = resting ? GWinSizeY - 35.f : QuickSlots::HintY - 10.f;
	constexpr COLORREF cream = RGB(255, 234, 193);
	const auto oldAlign = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
	if (!resting && GetCreatureAt({ VillageMap::BedX, VillageMap::BedY }))
		Utils::DrawText(hdc, { center, top }, L"다른 사람이 쉬고 있어요", true, 16, cream);
	else
	{
		if (resting)
		{
			const auto& stat = player->GetStat();
			const bool full = info.hp() >= info.maxhp() && stat.mp >= stat.maxMp;
			Utils::DrawText(hdc, { center - 205, top }, full ? L"회복 완료" : L"회복 중",
				true, 16, RGB(166, 222, 161));
			Utils::DrawText(hdc, { center - 94, top }, std::format(L"체력  {} / {}", info.hp(), info.maxhp()),
				true, 16, RGB(255, 161, 145));
			Utils::DrawText(hdc, { center + 32, top }, std::format(L"마나  {} / {}", stat.mp, stat.maxMp),
				true, 16, RGB(144, 199, 255));
		}
		const float keyX = resting ? center + 142 : center - 46;
		Utils::DrawRectColored(hdc, { keyX, top + 10 }, 60, 24, cream);
		Utils::DrawText(hdc, { keyX, top + 1 }, L"Space", true, 15, RGB(57, 35, 29));
		Utils::DrawText(hdc, { keyX + (resting ? 70 : 84), top }, resting ? L"일어나기" : L"침대에 눕기", true, 16, cream);
	}
	::SetTextAlign(hdc, oldAlign);
}

void GameScene::RenderTravelHint(HDC hdc)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.state() != IDLE || _dialogue.HasSpeaker() || _menu.IsOpen())
		return;

	const auto pos = player->GetCellPos();
	for (const auto& p : VillageMap::Data().portals)
	{
		if (p.from != _mapId || p.x != pos.x || p.y != pos.y ||
			(p.from != VillageMap::Neuti95Id && p.to != VillageMap::Neuti95Id && !VillageMap::IsSchool(p.from)))
			continue;
		const wchar_t key = p.direction == 'U' ? L'W' : p.direction == 'D' ? L'S' : p.direction == 'L' ? L'A' : L'D';
		wstring action;
		if (p.to == VillageMap::HeroHomeId)
			action = L"집에 들어가기";
		else if (p.to == VillageMap::EunhaMarketId)
			action = L"은하슈퍼 들어가기";
		else if (p.to == VillageMap::ArcadeId)
			action = L"오락실 들어가기";
		else if (p.to == VillageMap::StationeryId || p.to == VillageMap::BarberId || VillageMap::IsNeighborHome(p.to))
			action = std::format(L"{} 들어가기", VillageMap::Map(p.to).name);
		else if ((VillageMap::IsShopInterior(p.from) || VillageMap::IsNeighborHome(p.from)) && p.to == VillageMap::Neuti95Id)
			action = L"마을로 나가기";
		else if (p.from == VillageMap::Neuti95Id && p.to == VillageMap::SchoolFirstId)
			action = L"학교에 들어가기";
		else if (p.from == VillageMap::SchoolFirstId && p.to == VillageMap::SchoolSecondId)
			action = L"2층으로 올라가기";
		else if (p.from == VillageMap::SchoolSecondId && p.to == VillageMap::SchoolFirstId)
			action = L"1층으로 내려가기";
		else if (p.from == VillageMap::SchoolFirstId && p.to == VillageMap::Neuti95Id)
			action = L"운동장으로 나가기";
		else
			action = std::format(L"{}로 이동", VillageMap::Map(p.to).name);

		// At the south edge the camera stops before the player does.
		const bool nearBottom = VillageMap::IsSchool(_mapId) || _mapId == VillageMap::NorthForestId;
		float hintY = nearBottom ? GWinSizeY * 0.75f : float(QuickSlots::HintY);
		if (_mapId == VillageMap::Neuti95Id && NearbyInteraction(*player).resident)
			hintY -= 42.f;
		const auto text = std::format(L"[{}]  {}", key, action);
		const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
		const int hintWidth = VillageMap::IsNeighborHome(p.to) ? 256 : 216;
		Utils::DrawRectAlpha(hdc, { GWinSizeX / 2.f, hintY }, hintWidth, 34, RGB(34, 30, 40), 220);
		Utils::DrawText(hdc, { GWinSizeX / 2.f, hintY - 11.f }, text, true, 16, RGB(255, 234, 193));
		::SetTextAlign(hdc, align);
		return;
	}
}

void GameScene::RenderDebugger(HDC hdc) {
	// --- UI ---
	int32 objCnt = 0;
	wstring str = std::format(L"ObjectCount: {0}", objCnt);
	::TextOut(hdc, 180, 50, str.c_str(), static_cast<int32>(str.size()));

	// --- 카메라 오프셋 계산 ---
	// cameraPos = 플레이어 위치 (화면 중심)
	// offsetX/Y = 화면 좌상단의 월드 좌표
	//   예) cameraPos=(500,400), 화면=800x600 -> offsetX=100, offsetY=100
	Vec2 cameraPos = GET(SceneMgr)->GetCameraPos();
	float offsetX = (int32)cameraPos.x - GWinSizeX / 2;
	float offsetY = (int32)cameraPos.y - GWinSizeY / 2;

	float screenWidth = GET(Core)->GetScreenWidth();
	float screenHeight = GET(Core)->GetScreenHeight();

	// startX/Y = 그리드가 화면 가장자리에서 몇 픽셀 밀려야 하는지 (나머지 연산)
	//   예) offsetX=100, 타일크기=32 -> fmod(100,32) = 4 (3.125)
	//   -> x=-4부터 시작해야 월드 타일 경계와 그리드 선이 정렬됨
	float startX = fmod(offsetX, GPixcelWidth);
	float startY = fmod(offsetY, GPixcelHeight);

	// 폰트를 루프 밖에서 1번만 생성 (CreateFont는 비용이 큼)
	HFONT hFont = ::CreateFont(
		11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
		DEFAULT_CHARSET, 0, 0, 0, 0, L"Malgun Gothic"
	);
	HFONT oldFont = (HFONT)::SelectObject(hdc, hFont);
	::SetBkMode(hdc, TRANSPARENT); // 텍스트 배경 투명

	// --- 화면에 보이는 타일만 순회 ---
	// -startX / -startY부터 시작해서 월드 타일과 정렬
	// x,y = 각 타일의 화면상 좌상단 픽셀 좌표
	for (float y = - startY; y < screenHeight; y += GPixcelHeight) {
		for (float x = - startX; x < screenWidth; x += GPixcelWidth) {
			// 화면 픽셀 좌표 -> 월드 타일 인덱스 변환
			int32 tileX = static_cast<int32>(x + offsetX) / GPixcelWidth;
			int32 tileY = static_cast<int32>(y + offsetY) / GPixcelHeight;

			// 해당 타일이 이동 가능한지 체크 (tile->value != 1이면 이동 가능)
			bool canGo = CanGo(Vec2Int{ tileX, tileY });
			bool isEvent = GetEventAt(Vec2Int{ tileX, tileY });

			// 이동 불가 타일 -> 빨간색 반투명 사각형 (alpha=100)
			
			if (isEvent) {
				Utils::DrawRectAlpha(hdc,
					Pos{ x + GPixcelWidth / 2, y + GPixcelHeight / 2 },
					(int32)GPixcelWidth, (int32)GPixcelHeight, RGB(0, 0, 255), 100);
			}
			else
			{
				if (!canGo) {
					Utils::DrawRectAlpha(hdc,
						Pos{ x + GPixcelWidth / 2, y + GPixcelHeight / 2 },
						(int32)GPixcelWidth, (int32)GPixcelHeight, RGB(255, 0, 0), 100);
				}
			}

			// 이동 가능 -> 연두색 글씨, 이동 불가 -> 흰색 글씨
			::SetTextColor(hdc, canGo ? RGB(0, 255, 0) : RGB(255, 255, 255));
			wstring tileStr = std::format(L"({0},{1})", tileX, tileY);
			::TextOut(hdc, (int32)x, (int32)y + 18, tileStr.c_str(), static_cast<int32>(tileStr.size()));
		}
	}

	// 폰트 및 텍스트 설정 복원
	::SelectObject(hdc, oldFont);
	::DeleteObject(hFont);
	::SetBkMode(hdc, OPAQUE);
	::SetTextColor(hdc, RGB(0, 0, 0));

	// --- 그리드 선 (화면 영역만) ---
	// 세로선
	for (float x = -startX; x < screenWidth; x += GPixcelWidth) {
		Utils::DrawLineColored(hdc, { x, 0 }, { x, screenHeight }, RGB(0, 255, 0));
	}

	// 가로선
	for (float y = -startY; y < screenHeight; y += GPixcelHeight) {
		Utils::DrawLineColored(hdc, { 0, y }, { screenWidth, y }, RGB(0, 255, 0));
	}
}

bool GameScene::AddActor(Actor* actor)
{
	if (!Super::AddActor(actor))
		return false;

	if (dynamic_cast<Monster*>(actor))
		++_monsterCount;
	if (auto* door = dynamic_cast<HomeDoor*>(actor); door && !door->IsGate())
		_door = door;
	if (auto* resident = dynamic_cast<TownResident*>(actor))
		_residents[resident->GetId()] = resident;
	return true;
}

bool GameScene::RemoveActor(Actor* actor)
{
	if (!Super::RemoveActor(actor))
		return false;

	if (dynamic_cast<Monster*>(actor))
		--_monsterCount;
	if (actor == _dialogue.Speaker() || actor == GET(SceneMgr)->GetMyPlayer())
		_dialogue.Close();
	if (auto* resident = dynamic_cast<TownResident*>(actor))
		_residents.erase(resident->GetId());
	if (actor == _door)
		_door = nullptr;
	if (actor == _tilemapActor)
		_tilemapActor = nullptr;
	if (actor == GET(SceneMgr)->GetMyPlayer())
	{
		_arcade.Close();
		GET(SceneMgr)->SetMyPlayer(nullptr);
	}

	for (Actor* entry : _actors[LAYER_EVENT])
	{
		auto* event = dynamic_cast<EventTrigger*>(entry);
		if (event && event->GetOpener() == actor)
			event->SetOpener(nullptr);
	}
	return true;
}

void GameScene::SyncHomeDoor(uint32 elapsedMs)
{
	if (_door && elapsedMs < VillageMap::DoorEndMs)
		_door->Sync(elapsedMs);
}

void GameScene::Handle_S_ResidentSteps(const Protocol::S_ResidentSteps& pkt)
{
	if (_mapId != pkt.map_id())
		return;
	for (const auto& step : pkt.steps())
	{
		auto it = _residents.find(step.id());
		if (it != _residents.end())
			it->second->Apply(step);
	}
}

void GameScene::LoadMap(VillageMap::Id map, bool revived, uint32 experienceLost)
{
	// A revival includes a fresh room snapshot, even for a defeat at home.
	if (!revived && _tilemapActor && _mapId == map)
		return;

	// Carry the open pose across the map change even when the next snapshot
	// arrives in a later network tick.
	const bool crossing = !revived && _door && _door->IsMoving();
	_dialogue.Close();
	_arcade.Close();
	// A transfer keeps the local player, HUD and tilemap. All other actors belong to the old room.
	auto* tm = GET(ResMgr)->CreateTilemap(L"ActiveMap");
	VillageMap::LoadMap(*tm, map);
	if (_tilemapActor)
	{
		if (auto* shop = dynamic_cast<ShopUI*>(GetUIByName("ShopUI")); shop && shop->IsOpen())
			shop->Close();
		if (revived)
		{
			// Network dispatch precedes the current frame's outgoing inputs.
			GET(NetMgr)->DiscardPendingActions();
			_menu.Dismiss();
			if (auto* bag = GetUIByName("Inven")) bag->SetVisible(false);
			_quickSlots.Update(nullptr);
			_rewardUntil = 0;
		}
		auto* local = GET(SceneMgr)->GetMyPlayer();
		for (const auto layer : _actors)
		{
			for (auto* actor : layer)
			{
				if (actor == local || actor == _tilemapActor)
					continue;
				RemoveActor(actor);
			}
		}
		if (auto* miniMap = dynamic_cast<MiniMap*>(GetUIByName("MiniMap")))
			miniMap->RefreshTerrain();
	}
	else
	{
		_tilemapActor = new TilemapActor();
		_tilemapActor->SetLayer(LAYER_BACKGROUND);
		_tilemapActor->SetTilemap(tm);
		_tilemapActor->SetShowDebug(false);
		AddActor(_tilemapActor);
	}

	_mapId = map;
	_reviveUntil = revived ? ::GetTickCount64() + 2400 : 0;
	_reviveExperienceLost = experienceLost;
	GameResources::AddMap(*this, LAYER_OBJECT, map);
	if (crossing)
		SyncHomeDoor(VillageMap::DoorCrossMs);
	const auto& config = VillageMap::Map(map);
	if (config.merchantX >= 0 && config.merchantY >= 0)
	{
		auto* merchant = SpawnObject<StoreNcp>({ config.merchantX, config.merchantY });
		merchant->SetDir(DIR_DOWN);
		merchant->SetState(IDLE);
	}
}

void GameScene::LoadUI()
{
	int screenWidth = GET(Core)->GetScreenWidth();
	int screenHeight = GET(Core)->GetScreenHeight();

	Sprite* hpSprite = GET(ResMgr)->GetSprite(L"HpBar");
	Sprite* mpSprite = GET(ResMgr)->GetSprite(L"MpBar");
	Sprite* mnSprite = GET(ResMgr)->GetSprite(L"MoneyBar");
	Sprite* miniMapSprite = GET(ResMgr)->GetSprite(L"MiniMap");

	const Vec2Int hpSize = hpSprite->GetSize();
	const Vec2Int mpSize = mpSprite->GetSize();
	const Vec2Int miniMapSize = miniMapSprite->GetSize();

	RectBar* hpBar = new RectBar();
	hpBar->SetUIName("HpBar");
	hpBar->SetSprite(hpSprite);
	hpBar->SetColor(RGB(233, 75, 69));
	hpBar->SetVisible(true);
	hpBar->SetPos(Vec2(32 * 3, 32 * 1));

	RectBar* mpBar = new RectBar();
	mpBar->SetUIName("MpBar");
	mpBar->SetSprite(mpSprite);
	mpBar->SetColor(RGB(67, 139, 232));
	mpBar->SetVisible(true);
	mpBar->SetPos(Vec2(32 * 3, 32 * 2));

	RectBar* mnBar = new RectBar();
	mnBar->SetUIName("MnBar");
	mnBar->SetSprite(mnSprite);
	mnBar->SetVisible(true);
	mnBar->SetPos(Vec2(32 * 3, 32 * 3));

	RectBar* experienceBar = new RectBar();
	experienceBar->SetUIName("ExperienceBar");
	experienceBar->SetSprite(GET(ResMgr)->GetSprite(L"ExperienceBar"));
	experienceBar->SetVisible(true);
	experienceBar->SetPos({ 104.f, 128.f });

	//minimap
	MiniMap* miniMap = new MiniMap();
	miniMap->SetUIName("MiniMap");
	miniMap->SetSize({ 150, 150 });
	miniMap->SetSprite(miniMapSprite);
	miniMap->SetVisible(GET(ResMgr)->GetTilemap(L"ActiveMap") != nullptr);
	miniMap->SetPos({ screenWidth - 32.f - miniMap->GetSize().x * 0.5f, 92.f });
	miniMap->BeginPlay();

	// 상점 (처음엔 숨김, EventTrigger가 연다)
	ShopUI* shopUI = new ShopUI();
	shopUI->SetUIName("ShopUI");
	shopUI->SetSprite(GET(ResMgr)->GetSprite(L"Shop"));

	// Inven 생성
	Sprite* invenSprite = GET(ResMgr)->GetSprite(L"Inven");
	Inven* inven = new Inven();
	const Vec2Int panelSize = invenSprite->GetSize();
	inven->SetPos({ GWinSizeX - 32.f - panelSize.x * 0.5f, 56.f + panelSize.y * 0.5f });
	inven->SetSprite(invenSprite);
	inven->SetSize(panelSize);
	inven->SetUIName("Inven");
	inven->DefaultSetting();
	
	AddUI(hpBar);
	AddUI(mpBar);
	AddUI(mnBar);
	AddUI(experienceBar);
	AddUI(miniMap);
	// Foreground windows draw after the HUD and minimap.
	AddUI(shopUI);
	AddUI(inven);
	_menu.Bind(miniMap, inven, shopUI, _quickSlots);
	_quickSlots.Bind(*inven, *shopUI);
}

void GameScene::Handle_S_AddObject(Protocol::S_AddObject& pkt)
{
	uint64 myPlayerId = GET(SceneMgr)->GetMyPlayerId();

	const int32 size = pkt.objects_size();
	for (int32 i = 0; i < size; i++)
	{
		const Protocol::ObjectInfo& info = pkt.objects(i);
		if (myPlayerId == info.objectid() || info.map_id() != _mapId)
			continue;

		if (info.objecttype() == Protocol::OBJECT_TYPE_PLAYER)
		{
			Player* player = SpawnObject<Player>(Vec2Int{ info.posx(), info.posy() });
			player->SetDir(info.dir());
			player->SetState(info.state());
			player->SetName(info.name());
			player->info = info;
			player->SyncCombatStats();
		}
		else if (info.objecttype() == Protocol::OBJECT_TYPE_MONSTER)
		{
			Monster* monster = SpawnObject<Monster>(Vec2Int{ info.posx(), info.posy() });
			monster->SetDir(info.dir());
			monster->SetState(info.state());
			monster->SetName(info.name());
			monster->info = info;
		}
		else if (info.objecttype() == Protocol::OBJECT_TYPE_EVENT)
		{
			EventTrigger* event = SpawnObject<EventTrigger>(Vec2Int{ info.posx(), info.posy() });
			event->SetName(info.name());
			event->info = info;

			Sprite* sprite = GET(ResMgr)->GetSprite(L"MsgBox");
			event->SetSprite(sprite);

			// 상점 목록 (일단 하드코딩)
			event->SetShop(_mapId == VillageMap::EunhaMarketId ? L"은하슈퍼" : L"포션 상점", {
				{ Protocol::ITEM_TYPE_HP_POTION, L"HP 포션", 50, L"HP를 30 회복합니다." },
				{ Protocol::ITEM_TYPE_MP_POTION, L"MP 포션", 50, L"MP를 30 회복합니다." },
			});

			//AddActor(event);
		}
	}
}

void GameScene::Handle_S_RemoveObject(Protocol::S_RemoveObject& pkt)
{
	const int32 size = pkt.ids_size();
	for (int32 i = 0; i < size; i++)
	{
		const uint64 id = pkt.ids(i);

		GameObject* object = GetObject(id);
		if (auto* monster = dynamic_cast<Monster*>(object))
		{
			// RemoveActor schedules deletion. Only change layers until the death clip ends.
			std::erase(_actors[LAYER_OBJECT], monster);
			monster->SetLayer(LAYER_EFFECT);
			monster->SetState(DEAD);
			Super::AddActor(monster);
		}
		else if (object)
			RemoveActor(object);
	}
}

void GameScene::Handle_S_Attack(Protocol::S_Attack& pkt)
{

}

GameObject* GameScene::GetObject(uint64 id)
{
	for (auto layer : { LAYER_OBJECT, LAYER_EVENT })
	{
		for (Actor* actor : _actors[layer])
		{
			auto* object = dynamic_cast<GameObject*>(actor);
			if (object && object->info.objectid() == id)
				return object;
		}
	}
	return nullptr;
}

Player* GameScene::FindClosestPlayer(Vec2Int pos)
{
	float best = FLT_MAX;
	Player* ret = nullptr;

	for (Actor* actor : _actors[LAYER_OBJECT])
	{
		Player* player = dynamic_cast<Player*>(actor);
		if (player)
		{
			Vec2Int dir = pos - player->GetCellPos();
			float dist = dir.LengthSquared();
			if (dist < best)
			{
				dist = best;
				ret = player;
			}
		}
	}

	return ret;
}

// A* -> Dijikstra -> BFS -> Graph
// PQ
bool GameScene::FindPath(Vec2Int src, Vec2Int dest, vector<Vec2Int>& path, int32 maxDepth)
{
	// F = G + H
	// F = 최종 점수(작을 수록 좋음)
	// G = 시작점에서 해당 좌표까지 이동하는데 드는 비용
	// H = 목적지에서 해당 좌표까지 이동하는데 드는 비용
	int32 depth = abs(src.y - dest.y) + abs(src.x - dest.x);
	if (depth >= maxDepth)
		return false;

	priority_queue<PQNode, vector<PQNode>, greater<PQNode>> pq;
	map<Vec2Int, int32> best;
	map<Vec2Int, Vec2Int> parent;

	// 초기값
	{
		int32 cost = abs(dest.y - src.y) + abs(dest.x - src.x);

		pq.push(PQNode(cost, src));
		best[src] = cost;
		parent[src] = src;
	}

	bool found = false;

	while (pq.empty() == false)
	{
		// 제일 좋은 후보를 찾는다
		PQNode node = pq.top();
		pq.pop();

		// 더 짧은 경로를 뒤늦게 찾았다면 스킵
		if (best[node.pos] < node.cost)
			continue;

		// 목적지에 도착했으면 바로 종료
		if (node.pos == dest)
		{
			found = true;
			break;
		}

		// 방문
		for (int32 dir = 0; dir < 4; dir++)
		{
			Vec2Int nextPos = node.pos + front[dir];

			if (CanGo(nextPos) == false)
				continue;

			int32 depth = abs(src.y - nextPos.y) + abs(src.x - nextPos.x);
			if (depth >= maxDepth)
				continue;

			int32 cost = abs(dest.y - nextPos.y) + abs(dest.x - nextPos.x);
			int32 bestValue = best[nextPos];
			if (bestValue != 0)
			{
				// 다른 경로에서 더 빠른 길을 찾았으면 스킵
				if (bestValue <= cost)
					continue;
			}

			// 예약 진행
			best[nextPos] = cost;
			pq.push(PQNode(cost, nextPos));
			parent[nextPos] = node.pos;
		}
	}

	if (found == false)
	{
		float bestScore = FLT_MAX;

		for (auto& item : best)
		{
			Vec2Int pos = item.first;
			int32 score = item.second;

			// 동점이라면, 최초 위치에서 가장 덜 이동하는 쪽으로
			if (bestScore == score)
			{
				int32 dist1 = abs(dest.x - src.x) + abs(dest.y - src.y);
				int32 dist2 = abs(pos.x - src.x) + abs(pos.y - src.y);
				if (dist1 > dist2)
					dest = pos;
			}
			else if (bestScore > score)
			{
				dest = pos;
				bestScore = score;
			}
		}
	}

	path.clear();
	Vec2Int pos = dest;

	while (true)
	{
		path.push_back(pos);

		// 시작점
		if (pos == parent[pos])
			break;

		pos = parent[pos];
	}

	std::reverse(path.begin(), path.end());
	return true;
}

bool GameScene::CanGo(Vec2Int cellPos)
{
	if (_tilemapActor == nullptr)
		return false;

	Tilemap* tm = _tilemapActor->GetTilemap();
	if (tm == nullptr)
		return false;

	Tile* tile = tm->GetTileAt(cellPos);
	if (tile == nullptr)
		return false;

	for (const auto& entry : _residents)
		if (entry.second->Blocks(cellPos))
			return false;

	// Keep entrances and stairs accessible even with a player on the landing.
	if (auto* occupant = GetCreatureAt(cellPos))
	{
		if (!VillageMap::IsSharedLanding(_mapId, cellPos.x, cellPos.y) || !dynamic_cast<Player*>(occupant))
			return false;
	}

	// 못가는 지역
	for (Actor* actor : _actors[LAYER_OBJECT_BLOCK])
	{
		// GameObjectType
		SpriteActor* creature = dynamic_cast<SpriteActor*>(actor);
		if (creature)
		{
			Vec2 cpos = creature->GetPos();
			int x = cpos.x / 32;
			int y = cpos.y / 32;
			Vec2Int size = creature->GetSprite()->GetSize();
			int cx = size.x / 32 + x - 1;
			int cy = size.y / 32 + y - 1;
			if (x <= cellPos.x && cellPos.x <= cx
				&& y <= cellPos.y && cellPos.y <= cy)
				return false;
		}
	}

	return tile->value != 1;
}

Vec2 GameScene::ConvertPos(Vec2Int cellPos)
{
	Vec2 ret = {};

	if (_tilemapActor == nullptr)
		return ret;

	Tilemap* tm = _tilemapActor->GetTilemap();
	if (tm == nullptr)
		return ret;

	int32 size = tm->GetTileSize();
	Vec2 pos = _tilemapActor->GetPos();

	ret.x = pos.x + cellPos.x * size + (size / 2);
	ret.y = pos.y + cellPos.y * size + (size / 2);

	return ret;
}

Vec2Int GameScene::GetRandomEmptyCellPos()
{
	Vec2Int ret = { -1, -1 };

	if (_tilemapActor == nullptr)
		return ret;

	Tilemap* tm = _tilemapActor->GetTilemap();
	if (tm == nullptr)
		return ret;

	Vec2Int size = tm->GetMapSize();

	// 몇 번 시도?
	while (true)
	{
		int32 x = rand() % size.x;
		int32 y = rand() % size.y;
		Vec2Int cellPos{ x, y };

		if (CanGo(cellPos))
			return cellPos;
	}
}

GameObject* GameScene::GetGameObjectAt(Vec2Int cellPos)
{
	for (Actor* actor : _actors[LAYER_OBJECT])
	{
		GameObject* gameObject = dynamic_cast<GameObject*>(actor);
		if (gameObject && gameObject->info.posx() == cellPos.x && gameObject->info.posy() == cellPos.y)
			return gameObject;
	}

	return nullptr;
}

void GameScene::ToggleDebugger()
{
	if (this->isDebugger) {
		this->isDebugger = false;
	}
	else {
		this->isDebugger = true;
	}
}

void GameScene::TickMonsterSpawn()
{
	return;

	if (_monsterCount < DESIRED_COUNT)
		SpawnObjectAtRandomPos<Monster>();
}

