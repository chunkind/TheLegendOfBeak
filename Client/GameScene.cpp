#include "pch.h"
#include "GameScene.h"
#include "../Common/Fishing.h"
#include "../Common/Aquarium.h"
#include "AquariumArt.h"
#include "ServerSession.h"
#include "Utils.h"
#include "InputMgr.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Sprite.h"
#include "Actor.h"
#include "SpriteActor.h"
#include "TownResident.h"
#include "RooftopResidents.h"
#include "DayLighting.h"
#include "DayClockHud.h"
#include "../Common/DayClock.h"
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
#include "PlayerArt.h"
#include "EventTrigger.h"
#include "ShopUI.h"
#include "Inven.h"
#include "TopPanel.h"
#include "Button.h"
#include <algorithm>
#include <map>
#include <string_view>

// GDI resources are shared across frames until the debug overlay is closed.
struct GameScene::DebugGrid
{
	static constexpr int PanelLeft = 172;
	static constexpr int PanelWidth = 350;
	static constexpr int StatsHeight = 42;
	static constexpr int PanelHeight = 122;
	enum class Change { Adjust, Preset, Reset, Weather, Day, Season };
	struct Control
	{
		int x, y, width;
		const wchar_t* label;
		Change change;
		int value;

		RECT Bounds(int top) const
		{
			return { PanelLeft + x, top + y, PanelLeft + x + width, top + y + 21 };
		}
	};
	static constexpr Control Controls[] = {
		{ 91, 45, 48, L"-1시간", Change::Adjust, -60 },
		{ 143, 45, 48, L"+1시간", Change::Adjust, 60 },
		{ 195, 45, 38, L"-1분", Change::Adjust, -1 },
		{ 237, 45, 38, L"+1분", Change::Adjust, 1 },
		{ 279, 45, 62, L"원래 시간", Change::Reset, 0 },
		{ 44, 70, 34, L"자동", Change::Weather, Protocol::WEATHER_AUTO },
		{ 82, 70, 34, L"맑음", Change::Weather, Protocol::WEATHER_CLEAR },
		{ 120, 70, 29, L"비", Change::Weather, Protocol::WEATHER_RAIN },
		{ 153, 70, 29, L"눈", Change::Weather, Protocol::WEATHER_SNOW },
		{ 186, 70, 31, L"폭우", Change::Weather, Protocol::WEATHER_STORM },
		{ 223, 70, 36, L"06시", Change::Preset, 6 * 60 },
		{ 263, 70, 36, L"19시", Change::Preset, 19 * 60 },
		{ 303, 70, 38, L"23시", Change::Preset, 23 * 60 },
		{ 91, 95, 40, L"-1일", Change::Day, -1 },
		{ 135, 95, 40, L"+1일", Change::Day, 1 },
		{ 179, 95, 37, L"봄", Change::Season, int(Seasons::Season::Spring) },
		{ 220, 95, 38, L"여름", Change::Season, int(Seasons::Season::Summer) },
		{ 262, 95, 37, L"가을", Change::Season, int(Seasons::Season::Autumn) },
		{ 303, 95, 38, L"겨울", Change::Season, int(Seasons::Season::Winter) },
	};
	int controlsTop = -1; // Hit-test exactly where the last frame drew the panel.
	bool weatherOnly = false;

	bool Enabled(const Control& button) const
	{
		return !weatherOnly || button.change == Change::Weather;
	}

	static int Minute()
	{
		return int((DayClock::WorldMillis() % DayClock::DayMs) / (DayClock::HourMs / 60));
	}

	const Control* Hovered(int top) const
	{
		const auto* input = GET(InputMgr);
		if (top < 0 || !input->IsMouseInViewport()) return nullptr;
		for (const auto& control : Controls)
		{
			if (!Enabled(control)) continue;
			const auto rect = control.Bounds(top);
			if (::PtInRect(&rect, input->GetMousePos())) return &control;
		}
		return nullptr;
	}

	void Click() const
	{
		const auto* button = Hovered(controlsTop);
		if (!button) return;
		Protocol::C_DebugWorld pkt;
		switch (button->change)
		{
		case Change::Adjust: pkt.set_minute_delta(button->value); break;
		case Change::Preset: pkt.set_minute_of_day(button->value); break;
		case Change::Reset: pkt.set_reset_time(true); break;
		case Change::Weather: pkt.set_weather(static_cast<Protocol::DebugWeather>(button->value)); break;
		case Change::Day:
		{
			constexpr int days = Seasons::DaysPerYear;
			pkt.set_day_of_year((int(DayClock::DayOfYear()) + days + button->value) % days);
			break;
		}
		case Change::Season: pkt.set_day_of_year(button->value * Seasons::DaysPerSeason); break;
		}
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(pkt, C_DebugWorld));
	}

	explicit DebugGrid(HDC target)
	{
		tileFont = ::CreateFont(11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, 0, 0, 0, 0, L"Malgun Gothic");
		panelFont = ::CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, HANGUL_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Dotum");
		colors = ::CreateCompatibleDC(target);
		bitmap = ::CreateCompatibleBitmap(target, PanelWidth, GPixcelHeight + PanelHeight);
		if (!colors || !bitmap || !::SelectObject(colors, bitmap))
			return;

		RECT tile{ 0, 0, GPixcelWidth, GPixcelHeight };
		const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
		::SetDCBrushColor(colors, RGB(255, 0, 0));
		::FillRect(colors, &tile, brush);
		::OffsetRect(&tile, GPixcelWidth, 0);
		::SetDCBrushColor(colors, RGB(0, 0, 255));
		::FillRect(colors, &tile, brush);
		const RECT panel{ 0, GPixcelHeight, PanelWidth, GPixcelHeight + PanelHeight };
		::SetDCBrushColor(colors, RGB(52, 29, 33));
		::FillRect(colors, &panel, brush);
		ready = true;
	}

	~DebugGrid()
	{
		if (colors) ::DeleteDC(colors);
		if (bitmap) ::DeleteObject(bitmap);
		if (tileFont) ::DeleteObject(tileFont);
		if (panelFont) ::DeleteObject(panelFont);
	}

	DebugGrid(const DebugGrid&) = delete;
	DebugGrid& operator=(const DebugGrid&) = delete;

	void DrawTile(HDC target, int x, int y, Vec2Int cell, bool canGo, bool event)
	{
		if (event || !canGo)
		{
			constexpr BLENDFUNCTION blend{ AC_SRC_OVER, 0, 100, 0 };
			::AlphaBlend(target, x, y, GPixcelWidth, GPixcelHeight, colors,
				event ? GPixcelWidth : 0, 0, GPixcelWidth, GPixcelHeight, blend);
		}

		auto [it, added] = labels.try_emplace(cell);
		if (added)
			it->second = std::format(L"({},{})", cell.x, cell.y);
		const auto& text = it->second;
		::SetTextColor(target, canGo ? RGB(31, 69, 63) : RGB(255, 246, 227));
		::TextOut(target, x, y + 18, text.c_str(), static_cast<int>(text.size()));
	}

	void DrawPanel(HDC dc, const GameScene& scene, std::optional<Vec2Int> mouseCell, int top, bool controls)
	{
		controlsTop = controls ? top : -1;
		const int height = controls ? PanelHeight : StatsHeight;
		constexpr int left = PanelLeft;
		constexpr COLORREF beige = RGB(228, 191, 146);
		constexpr COLORREF ivory = RGB(255, 246, 227);
		constexpr COLORREF gold = RGB(255, 213, 123);

		const int saved = ::SaveDC(dc);
		if (!saved)
			return;

		// Draw the panel from the same cached bitmap as the collision colors.
		constexpr BLENDFUNCTION shade{ AC_SRC_OVER, 0, 204, 0 };
		::AlphaBlend(dc, left, top, PanelWidth, height, colors, 0, GPixcelHeight,
			PanelWidth, height, shade);
		::SelectObject(dc, ::GetStockObject(DC_PEN));
		::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
		::SetDCPenColor(dc, RGB(192, 141, 89));
		::RoundRect(dc, left, top, left + PanelWidth, top + height, 5, 5);
		::SetDCPenColor(dc, RGB(174, 120, 85));
		for (int x : { 118, 236 })
		{
			::MoveToEx(dc, left + x, top + 7, nullptr);
			::LineTo(dc, left + x, top + StatsHeight - 7);
		}

		if (panelFont)
			::SelectObject(dc, panelFont);
		::SetBkMode(dc, TRANSPARENT);
		::SetTextAlign(dc, TA_LEFT | TA_TOP);
		auto text = [&](int x, int row, int width, std::wstring_view value, COLORREF color, UINT align = DT_LEFT)
		{
			RECT bounds{ left + x, top + 4 + row * 17, left + x + width, top + 21 + row * 17 };
			::SetTextColor(dc, color);
			::DrawTextW(dc, value.data(), static_cast<int>(value.size()), &bounds,
				DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
		};

		const auto fps = GET(TimeMgr)->GetFps();
		const auto rateColor = fps >= 60 ? RGB(168, 195, 86) : fps >= 30 ? RGB(255, 183, 68) : RGB(237, 101, 80);
		auto count = std::to_wstring(scene.GetActorCount());
		for (auto i = count.size(); i > 3; i -= 3)
			count.insert(i - 3, 1, L',');

		const auto& mapName = VillageMap::Map(scene.GetMapId()).name;
		if (scene.GetMapId() == VillageMap::HeroHomeId && mapName == L"주인공의 옥탑방")
			text(11, 0, 97, std::format(L"{}의 옥탑방", PlayerArt::Name(PlayerArt::Selected())), gold);
		else
			text(11, 0, 97, mapName, gold);
		text(129, 0, 46, std::format(L"{} FPS", fps), rateColor);
		text(176, 0, 50, std::format(L"{:.1f} ms", DT * 1000.f), ivory, DT_RIGHT);
		text(247, 0, 28, L"객체", beige);
		text(278, 0, 61, count, ivory, DT_RIGHT);

		auto point = [](Vec2Int p) { return std::format(L"({}, {})", p.x, p.y); };
		auto* player = GET(SceneMgr)->GetMyPlayer();
		const auto* input = GET(InputMgr);
		text(11, 1, 40, L"캐릭터", beige);
		text(53, 1, 55, player ? point(player->GetCellPos()) : L"-", ivory, DT_RIGHT);
		text(129, 1, 40, L"마우스", beige);
		text(171, 1, 55, mouseCell ? point(*mouseCell) : L"-", ivory, DT_RIGHT);
		text(247, 1, 28, L"픽셀", beige);
		text(278, 1, 61, input->IsMouseInViewport() ? point(input->GetMousePos()) : L"-", ivory, DT_RIGHT);
		if (controls)
		{
			::MoveToEx(dc, left + 9, top + 40, nullptr);
			::LineTo(dc, left + PanelWidth - 9, top + 40);
			::MoveToEx(dc, left + 220, top + 72, nullptr);
			::LineTo(dc, left + 220, top + 89);

			// Use acknowledged values so all clients show the same active settings.
			const int minute = Minute();
			const bool manual = DayClock::DebugTimeActive();
			const auto weather = DayClock::DebugWeather();
			const auto day = DayClock::DayOfYear();
			// Do not change the calendar or freeze/thaw the water under an active line.
			weatherOnly = player && player->FishingLine().CastInProgress();
			const auto* hover = Hovered(top);
			const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
			auto label = [&](RECT rect, const wchar_t* value, COLORREF color)
			{
				::SetTextColor(dc, color);
				::DrawTextW(dc, value, -1, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
			};
			label({ left + 8, top + 45, left + 38, top + 66 }, L"시간", beige);
			const auto clock = std::format(L"{:02}:{:02}", minute / 60, minute % 60);
			label({ left + 42, top + 45, left + 86, top + 66 }, clock.c_str(), manual ? gold : ivory);
			label({ left + 8, top + 70, left + 38, top + 91 }, L"날씨", beige);
			label({ left + 8, top + 95, left + 38, top + 116 }, L"계절", beige);
			const auto date = std::format(L"{}일째", day % Seasons::DaysPerSeason + 1);
			label({ left + 42, top + 95, left + 86, top + 116 }, date.c_str(), manual ? gold : ivory);
			for (const auto& button : Controls)
			{
				const bool active = (button.change == Change::Reset && !manual) ||
					(button.change == Change::Preset && manual && button.value == minute) ||
					(button.change == Change::Season && unsigned(button.value) == day / Seasons::DaysPerSeason) ||
					(button.change == Change::Weather && unsigned(button.value) == weather);
				const bool hot = hover == &button;
				const RECT r = button.Bounds(top);
				if (!Enabled(button))
				{
					label(r, button.label, active ? beige : RGB(168, 143, 122));
					continue;
				}
				::SetDCBrushColor(dc, active ? gold : hot ? RGB(132, 80, 62) : RGB(80, 51, 56));
				::FillRect(dc, &r, brush);
				::SetDCBrushColor(dc, hot ? ivory : active ? RGB(229, 171, 89) : RGB(174, 120, 85));
				::FrameRect(dc, &r, brush);
				label(r, button.label, active ? RGB(52, 29, 33) : ivory);
			}
		}
		::RestoreDC(dc, saved);
	}

	HFONT tileFont = nullptr;
	HFONT panelFont = nullptr;
	HDC colors = nullptr;
	HBITMAP bitmap = nullptr;
	bool ready = false;
	std::map<Vec2Int, std::wstring> labels;
};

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

	// Keep the existing connection and profile lease from character selection.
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
	if (!player || !player->CanUseQuickSlots() || _aquarium.IsOpen() || _menu.IsOpen() || _dialogue.HasSpeaker() || _arcade.IsOpen())
		return nullptr;
	return player;
}

void GameScene::Update()
{
	// Consume the closing key for the full frame as well. Esc must not also open the menu.
	auto action = GameMenuUI::Action::Consume;
	if (_aquarium.IsOpen())
	{
		const auto* player = GET(SceneMgr)->GetMyPlayer();
		if (!player || player->info.hp() <= 0 || player->info.resting() || player->info.state() != IDLE ||
			!Aquarium::IsNearby(_mapId, player->info.posx(), player->info.posy()))
			_aquarium.Close();
		else
			_aquarium.Update();
	}
	else if (_arcade.IsOpen())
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
	{
		auto* player = QuickSlotPlayer();
		auto* line = player && !GetUIByName("Inven")->IsVisible() ? &player->FishingLine() : nullptr;
		// Check before Update so a click closing the tackle window cannot reach the panel.
		const bool fishing = line && line->CastInProgress();
		if (!line || !line->Update(*player))
			action = _menu.Update();

		// Handle the overlay before fishing captures gameplay input (including Space and Esc).
		if (action == GameMenuUI::Action::Pass || fishing)
		{
			auto* input = GET(InputMgr);
			if (player && input->GetButtonUp(KeyType::P))
				ToggleDebugger();
			if (_debugGrid && input->GetButtonDown(KeyType::LeftMouse) && CanAdjustWorld())
				_debugGrid->Click();
		}
	}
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

	auto weather = _weather;
	weather.timeMs = DayClock::WorldMillis();
	const double hour = weather.timeMs ? DayClock::HourAt(weather.timeMs) : 12.;
	const auto sky = weather.CurrentSky();
	const bool raining = sky == Weather::Sky::Rain || sky == Weather::Sky::Storm;
	// Residents visiting their homes stay dry. Only the view outside uses the street weather.
	if (_mapId == VillageMap::Neuti95Id || _mapId == VillageMap::HillVillageId)
		for (const auto& [id, person] : _residents)
			person->SetRaining(raining);
	if (_streetView) _streetView->SetRaining(raining);
	_rainSound.Update(weather.snow ? 0.f : weather.intensity, VillageMap::IsInterior(_mapId),
		weather.timeMs, weather.lightningMs);
	if (_lighting) _lighting->Begin(hour, weather, _playerLines);
	RenderWorld(hdc, _lighting.get());
	if (auto* angler = QuickSlotPlayer(); angler && angler->FishingLine().ChoosingBait())
	{
		angler->FishingLine().RenderTackle(hdc, *angler, weather.storm, !weather.snow && weather.intensity > 0);
		return;
	}
	if (_aquarium.IsOpen())
	{
		_aquarium.Render(hdc);
		return;
	}
	if (_arcade.IsOpen())
	{
		_arcade.Render(hdc);
		if (auto* money = dynamic_cast<RectBar*>(GetUIByName("MnBar")); money && money->IsVisible())
			money->RenderBalance(hdc, _arcade.DisplayedMoney());
	}
	if (isDebugger)
		RenderDebugger(hdc);
	if (_arcade.IsOpen())
		return;

	RenderTravelHint(hdc);
	RenderMonsterReward(hdc);
	auto* owner = QuickSlotPlayer();
	if (owner) _quickSlots.Render(hdc, *owner);
	if (GET(SceneMgr)->GetMyPlayer() && !_progressUnavailable && !_quickSlots.SaveUnavailable())
		DrawDayClock(hdc, hour, sky);
	if (_mapId == VillageMap::HeroHomeId)
	{
		if (_sleep) RenderSleep(hdc);
		RenderBedHint(hdc);
	}
	RenderUI(hdc);
	if (owner) _quickSlots.RenderDrag(hdc, *owner);
	RenderInteraction(hdc);
	if (::GetTickCount64() < _worldNoticeUntil && !isDebugger && !_menu.IsOpen() && !_sleep)
	{
		const float x = GWinSizeX / 2.f;
		Utils::DrawRectAlpha(hdc, { x, 36.f }, 336, 34, RGB(35, 57, 57), 225);
		const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
		Utils::DrawText(hdc, { x, 25.f }, _worldNotice, true, 16, RGB(255, 235, 186));
		::SetTextAlign(hdc, align);
	}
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
	if (Aquarium::IsNearby(_mapId, here.x, here.y))
	{
		const auto offset = Aquarium::Offset();
		const int x = std::clamp(here.x, Aquarium::Left + offset.x, Aquarium::Right + offset.x);
		return { nullptr, nullptr, { x, Aquarium::Row + offset.y }, false, false, true };
	}
	if (Fishing::AtShop(_mapId, here.x, here.y))
		return { nullptr, nullptr, { here.x, Fishing::ShopY }, false, true };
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
		if (VillageMap::IsArcadeOwner(r->GetId()))
		{
			// Speak across the counter from any of the three cells in front of the clerk.
			if (here.y == VillageMap::ArcadeAisleY && abs(here.x - VillageMap::ArcadeOwnerX) <= 1)
				return { r, nullptr, { here.x, VillageMap::ArcadeOwnerY } };
		}
		else if (r->CanTalk() || r->IsSleeping())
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
	if (_aquarium.IsOpen() || _menu.IsOpen() || _dialogue.HasSpeaker() || _arcade.IsOpen())
		return true;
	const auto target = NearbyInteraction(player);
	if (!target.resident && !target.shop && !target.machine && !target.fishingShop && !target.aquarium)
		return false;
	if (target.resident && target.resident->IsSleeping())
		return true; // No conversation or accidental attack beside a sleeper.

	// Report a turn as an idle step, never as an attack or a shop event.
	const auto dir = player.GetLookAtDir(target.cell);
	const bool update = dir != player.info.dir() || player.info.state() == MOVE;
	player.SetDir(dir);
	player.SetState(IDLE);
	if (update)
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(player.GetCellPos()));

	if (target.aquarium)
	{
		if (auto* bag = GetUIByName("Inven")) bag->SetVisible(false);
		_aquarium.Open();
	}
	else if (target.fishingShop)
	{
		if (auto* store = dynamic_cast<ShopUI*>(GetUIByName("ShopUI")))
			store->OpenFishing();
	}
	else if (target.machine)
		_arcade.Open();
	else if (target.shop)
	{
		target.shop->SetOpener(&player);
		target.shop->StartEvent();
		player.SetState(EVENT);
	}
	else
		_dialogue.Start(*target.resident, _mapId, _weather.storm);
	return true;
}

void GameScene::RenderInteraction(HDC dc)
{
	if (_menu.IsOpen() || !_mapId)
		return;
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.hp() <= 0 || (player->info.state() != IDLE && player->info.state() != MOVE))
		return;

	Interaction nearby;
	if (!_dialogue.HasSpeaker() && !player->FishingLine().Active())
		nearby = NearbyInteraction(*player);
	if (nearby.aquarium)
		AquariumArt::DrawHint(dc);
	else if (nearby.machine)
		ArcadeRps::RenderHint(dc);
	else if (_dialogue.HasSpeaker() || nearby.resident || nearby.shop)
		_dialogue.Render(dc, nearby.resident, nearby.shop != nullptr);
	else if (player->info.state() == IDLE && (nearby.fishingShop || !GetUIByName("Inven")->IsVisible()))
		player->FishingLine().RenderHint(dc, *player);
}

void GameScene::Handle_S_SkillState(const Protocol::S_SkillState& pkt, const QuickSlotStore& bindings)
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
		_quickSlots.LoadBindings(_progressUnavailable ? QuickSlotStore{} : bindings, *player);
		_bindingsLoaded = true;
	}
}

void GameScene::Handle_S_Fish(const Protocol::S_Fish& pkt)
{
	auto* player = dynamic_cast<Player*>(GetObject(pkt.player_id()));
	if (!player) return;

	player->FishingLine().Receive(pkt, dynamic_cast<MyPlayer*>(player));
	if (player->FishingLine().Active())
		player->SetDir(pkt.dir());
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

// Only a server-confirmed overnight rest changes the view. A revival uses the same bed.
void GameScene::OnSleep(uint32 durationMs, bool morning)
{
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	if (_mapId != VillageMap::HeroHomeId || !player || (!morning && !player->info.resting()))
		return;

	// A second player can join or leave mid-fade. Start from the current brightness.
	const auto now = ::GetTickCount64();
	const BYTE shade = _sleep ? _sleep->Shade(now) : 0;
	_sleep = SleepView{ now, durationMs, morning, shade };
}

BYTE GameScene::SleepView::Shade(uint64 now) const
{
	const float t = std::clamp(float(now - started) / 900.f, 0.f, 1.f);
	const float target = durationMs && !morning ? 184.f : 0.f;
	return BYTE(initialShade + (target - initialShade) * t * t * (3.f - 2.f * t));
}

void GameScene::RenderSleep(HDC hdc)
{
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	const auto now = ::GetTickCount64();
	const auto& view = *_sleep;
	const auto elapsed = now - view.started;
	// Movement and Space both cancel via S_Move. Never hold a dark screen on a lost connection.
	if (!player || (view.morning ? elapsed >= 2200 : !player->info.resting() ||
		(view.durationMs && elapsed > uint64(view.durationMs) + 2000)))
	{
		_sleep.reset();
		return;
	}

	constexpr float x = GWinSizeX / 2.f;
	if (const BYTE shade = view.Shade(now))
		Utils::DrawRectAlpha(hdc, { x, GWinSizeY / 2.f }, GWinSizeX, GWinSizeY, RGB(18, 20, 38), shade);

	// The upper margin is clear of the window and pillow. Keep the wake key and vitals below.
	constexpr COLORREF gold = RGB(255, 213, 123);
	constexpr COLORREF cream = RGB(255, 236, 192);
	const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
	if (view.morning)
	{
		Utils::DrawText(hdc, { x, 74.f }, std::format(L"{:02}:00   아침이 밝았어요", DayClock::WakeHour),
			true, 17, gold);
	}
	else
	{
		Utils::DrawText(hdc, { x, 63.f }, std::format(L"아침 {}시까지 자는 중", DayClock::WakeHour), true, 17, cream);
		if (view.durationMs)
		{
			constexpr int width = 160, left = (GWinSizeX - width) / 2;
			const int tip = left + int((std::min)(elapsed, uint64(view.durationMs)) * width / view.durationMs);
			const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
			const auto oldColor = ::SetDCBrushColor(hdc, RGB(74, 80, 106));
			RECT track{ left, 100, left + width, 102 };
			::FillRect(hdc, &track, brush);
			track.right = tip;
			::SetDCBrushColor(hdc, gold);
			::FillRect(hdc, &track, brush);
			::SetDCBrushColor(hdc, cream);
			for (int dy = -3; dy <= 3; ++dy)
			{
				const int radius = 3 - abs(dy);
				const RECT row{ tip - radius, 100 + dy, tip + radius + 1, 101 + dy };
				::FillRect(hdc, &row, brush);
			}
			::SetDCBrushColor(hdc, oldColor);
		}
		else
			Utils::DrawText(hdc, { x, 91.f }, L"다른 플레이어가 있어 시간이 평소대로 흘러요.", false, 14, RGB(183, 207, 225));
	}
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
	const auto bed = VillageMap::BedCell();
	if (!resting && GetCreatureAt({ bed.x, bed.y }))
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
		const bool overnight = !resting && DayClock::IsNight(DayClock::Hour());
		const float keyX = resting ? center + 142 : overnight ? center - 71 : center - 46;
		Utils::DrawRectColored(hdc, { keyX, top + 10 }, 60, 24, cream);
		Utils::DrawText(hdc, { keyX, top + 1 }, L"Space", true, 15, RGB(57, 35, 29));
		if (overnight)
			Utils::DrawText(hdc, { center + 36, top }, std::format(L"아침 {}시까지 자기", DayClock::WakeHour), true, 16, cream);
		else
			Utils::DrawText(hdc, { keyX + (resting ? 70 : 84), top }, resting ? L"일어나기" : L"침대에 눕기", true, 16, cream);
	}
	::SetTextAlign(hdc, oldAlign);
}

void GameScene::RenderTravelHint(HDC hdc)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.state() != IDLE || player->info.resting() || _dialogue.HasSpeaker() || _menu.IsOpen())
		return;

	const auto pos = player->GetCellPos();
	for (const auto& p : VillageMap::Data().portals)
	{
		if (p.from != _mapId || p.x != pos.x || p.y != pos.y)
			continue;
		if (_door && _door->IsMoving() && VillageMap::IsHomeDoor(p))
			continue;
		const wchar_t key = p.direction == 'U' ? L'W' : p.direction == 'D' ? L'S' : p.direction == 'L' ? L'A' : L'D';
		wstring action;
		if (p.to == VillageMap::HeroHomeId)
			action = L"옥탑방 들어가기";
		else if (p.from == VillageMap::HeroHomeId && p.to == VillageMap::OldHouseRoofId)
			action = L"옥상으로 나가기";
		else if (p.from == VillageMap::SchoolFirstId && p.to == VillageMap::SchoolSecondId)
			action = L"2층으로 올라가기";
		else if (p.from == VillageMap::SchoolSecondId && p.to == VillageMap::SchoolFirstId)
			action = L"1층으로 내려가기";
		else if (p.to == VillageMap::OldHouseRoofId)
			action = L"옥상으로 올라가기";
		else if (p.from == VillageMap::OldHouseRoofId)
			action = L"계단으로 내려가기";
		else if (p.from == VillageMap::OldHouseSecondId)
			action = L"바깥 계단으로 나가기";
		else if (VillageMap::IsShopInterior(p.to) || VillageMap::IsNeighborHome(p.to))
			action = std::format(L"{} 들어가기", VillageMap::Map(p.to).name);
		else if (p.from == VillageMap::Neuti95Id && p.to == VillageMap::SchoolFirstId)
			action = L"학교에 들어가기";
		else if (p.from == VillageMap::SchoolFirstId && p.to == VillageMap::Neuti95Id)
			action = L"운동장으로 나가기";
		else
		{
			const auto& name = VillageMap::Map(p.to).name;
			// Hangul syllables take 으로 after a final consonant except ㄹ (index 8).
			const auto last = name.empty() ? L' ' : name.back();
			const int coda = last >= L'가' && last <= L'힣' ? (last - L'가') % 28 : 0;
			const auto verb = VillageMap::IsInterior(p.from) && !VillageMap::IsInterior(p.to) ? L"나가기" : L"이동";
			action = std::format(L"{}{} {}", name, coda == 0 || coda == 8 ? L"로" : L"으로", verb);
		}

		// At the south edge the camera stops before the player does.
		const bool nearBottom = VillageMap::IsSchool(_mapId) || _mapId == VillageMap::NorthForestId;
		float hintY = nearBottom ? GWinSizeY * 0.75f : float(QuickSlots::HintY);
		if (_mapId == VillageMap::Neuti95Id || _mapId == VillageMap::HillVillageId)
		{
			const auto nearby = NearbyInteraction(*player);
			if (nearby.resident || nearby.shop)
				hintY -= 42.f;
		}
		const auto text = std::format(L"[{}]  {}", key, action);
		const auto align = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
		const int hintWidth = VillageMap::IsNeighborHome(p.to) || VillageMap::IsShopInterior(p.to) || p.to == VillageMap::Neuti95Id ? 256 : 216;
		Utils::DrawRectAlpha(hdc, { GWinSizeX / 2.f, hintY }, hintWidth, 34, RGB(34, 30, 40), 220);
		Utils::DrawText(hdc, { GWinSizeX / 2.f, hintY - 11.f }, text, true, 16, RGB(255, 234, 193));
		::SetTextAlign(hdc, align);
		return;
	}
}

static Vec2Int CameraTopLeft()
{
	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	return { static_cast<int32>(camera.x) - GWinSizeX / 2, static_cast<int32>(camera.y) - GWinSizeY / 2 };
}

std::optional<Vec2Int> GameScene::GetMouseCell() const
{
	const auto* input = GET(InputMgr);
	if (!input->IsMouseInViewport() || _arcade.IsOpen())
		return std::nullopt;

	// Check the pixel bounds before division so the margins of small rooms stay outside tile zero.
	const Vec2Int world = CameraTopLeft() + Vec2Int{ input->GetMousePos() };
	if (world.x < 0 || world.x >= VillageMap::Columns(_mapId) * GPixcelWidth ||
		world.y < 0 || world.y >= VillageMap::Rows(_mapId) * GPixcelHeight)
		return std::nullopt;

	return Vec2Int{ world.x / GPixcelWidth, world.y / GPixcelHeight };
}

bool GameScene::CanAdjustWorld()
{
	const auto session = GET(NetMgr)->GetSession();
	if (!session || !GET(NetMgr)->IsLocalServer() || session->World().visiting()) return false;
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.resting() || _sleep || _menu.IsOpen() || _arcade.IsOpen() || _dialogue.HasSpeaker())
		return false;
	for (const auto* name : { "Inven", "ShopUI" })
		if (auto* window = GetUIByName(name); window && window->IsVisible()) return false;
	return DayClock::WorldMillis() != 0;
}

void GameScene::RenderDebugger(HDC hdc)
{
	if (!_debugGrid)
		_debugGrid = std::make_unique<DebugGrid>(hdc);
	if (!_debugGrid->ready)
		return;

	// Leave room for the temporary reward and revival messages above the panel.
	const auto now = ::GetTickCount64();
	const bool reward = now < _rewardUntil;
	const int top = reward && _rewardLevel ? 110 : (reward || now < _reviveUntil) ? 56 : 11;
	const bool controls = CanAdjustWorld();
	const int height = controls ? DebugGrid::PanelHeight : DebugGrid::StatsHeight;
	const auto mouseCell = GetMouseCell();
	if (!_arcade.IsOpen())
	{
		if (const int saved = ::SaveDC(hdc))
		{
			// Show the world through the translucent panel without a second layer of numbers.
			::ExcludeClipRect(hdc, DebugGrid::PanelLeft, top,
				DebugGrid::PanelLeft + DebugGrid::PanelWidth, top + height);
			RenderDebugGrid(hdc, mouseCell);
			::RestoreDC(hdc, saved);
		}
	}
	_debugGrid->DrawPanel(hdc, *this, mouseCell, top, controls);
}

void GameScene::RenderDebugGrid(HDC hdc, std::optional<Vec2Int> mouseCell)
{
	const auto [offsetX, offsetY] = CameraTopLeft();
	const int startX = -(offsetX % GPixcelWidth);
	const int startY = -(offsetY % GPixcelHeight);
	const int firstX = (startX + offsetX) / GPixcelWidth;
	const int firstY = (startY + offsetY) / GPixcelHeight;

	// Only dynamic occupancy changes each frame. Terrain is already cached in ActiveMap.
	struct Occupancy
	{
		Creature* creature = nullptr;
		bool resident = false;
		bool event = false;
	};
	constexpr int columns = (GWinSizeX + GPixcelWidth - 1) / GPixcelWidth + 1;
	constexpr int rows = (GWinSizeY + GPixcelHeight - 1) / GPixcelHeight + 1;
	Occupancy visible[rows][columns]{};
	auto lookup = [&](Vec2Int cell) -> Occupancy*
	{
		if (cell.x < 0 || cell.y < 0 || cell.x < firstX || cell.x >= firstX + columns ||
			cell.y < firstY || cell.y >= firstY + rows)
			return nullptr;
		return &visible[cell.y - firstY][cell.x - firstX];
	};

	// Match GetCreatureAt's first occupant, excluding monsters moved to the effects layer.
	for (Actor* actor : _actors[LAYER_OBJECT])
	{
		auto* creature = dynamic_cast<Creature*>(actor);
		if (!creature)
			continue;
		if (auto* slot = lookup(creature->GetCellPos()); slot && !slot->creature)
			slot->creature = creature;
	}
	for (const auto& [id, resident] : _residents)
	{
		if (const auto step = resident->ReservedCells())
		{
			if (auto* slot = lookup(step->first)) slot->resident = true;
			if (auto* slot = lookup(step->second)) slot->resident = true;
		}
	}
	for (Actor* actor : _actors[LAYER_EVENT])
	{
		auto* event = dynamic_cast<EventTrigger*>(actor);
		if (!event)
			continue;
		if (auto* slot = lookup(event->GetCellPos()))
			slot->event = true;
	}

	if (_debugGrid->tileFont)
		::SelectObject(hdc, _debugGrid->tileFont);
	::SetBkMode(hdc, TRANSPARENT);
	for (int y = startY, row = 0; y < GWinSizeY; y += GPixcelHeight, ++row)
	{
		for (int x = startX, col = 0; x < GWinSizeX; x += GPixcelWidth, ++col)
		{
			const Vec2Int cell{ firstX + col, firstY + row };
			const auto& slot = visible[row][col];
			const bool canGo = !slot.resident && CanEnterCell(cell, slot.creature);
			_debugGrid->DrawTile(hdc, x, y, cell, canGo, slot.event);
		}
	}

	::SelectObject(hdc, ::GetStockObject(DC_PEN));
	::SetDCPenColor(hdc, RGB(76, 128, 61));
	for (int x = startX; x < GWinSizeX; x += GPixcelWidth)
	{
		::MoveToEx(hdc, x, 0, nullptr);
		::LineTo(hdc, x, GWinSizeY);
	}
	for (int y = startY; y < GWinSizeY; y += GPixcelHeight)
	{
		::MoveToEx(hdc, 0, y, nullptr);
		::LineTo(hdc, GWinSizeX, y);
	}

	if (mouseCell)
	{
		const int x = mouseCell->x * GPixcelWidth - offsetX;
		const int y = mouseCell->y * GPixcelHeight - offsetY;
		constexpr BLENDFUNCTION shade{ AC_SRC_OVER, 0, 80, 0 };
		::AlphaBlend(hdc, x, y, GPixcelWidth, GPixcelHeight, _debugGrid->colors,
			0, GPixcelHeight, GPixcelWidth, GPixcelHeight, shade);
		const RECT tile{ x, y, x + GPixcelWidth, y + GPixcelHeight };
		::SetDCBrushColor(hdc, RGB(255, 232, 82));
		::FrameRect(hdc, &tile, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}
}

bool GameScene::AddActor(Actor* actor)
{
	if (!Super::AddActor(actor))
		return false;

	if (auto* player = dynamic_cast<Player*>(actor))
		_playerLines.push_back(&player->FishingLine());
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

	if (actor == _dialogue.Speaker() || actor == GET(SceneMgr)->GetMyPlayer())
		_dialogue.Close();
	if (auto* resident = dynamic_cast<TownResident*>(actor))
		_residents.erase(resident->GetId());
	if (auto* player = dynamic_cast<Player*>(actor))
		std::erase(_playerLines, &player->FishingLine());
	if (_lighting) _lighting->Forget(actor);
	if (actor == _streetView)
		_streetView = nullptr;
	if (actor == _door)
		_door = nullptr;
	if (actor == _tilemapActor)
		_tilemapActor = nullptr;
	if (actor == GET(SceneMgr)->GetMyPlayer())
	{
		_arcade.Close();
		_aquarium.Reset();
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

void GameScene::OnWorldState(const Protocol::S_World& previous, const Protocol::S_World& state)
{
	if (!previous.capacity()) return;
	if (previous.visiting() != state.visiting())
	{
		// The next full snapshot may have the same map ID in a different world.
		_changingWorld = true;
		_menu.CloseWorldMenu();
		GET(NetMgr)->DiscardPendingActions();
		if (state.visiting())
			_worldNotice = std::format(L"{}의 월드에 도착했어요", PlayerArt::Name(state.host()));
		else if (state.result() == Protocol::WORLD_HOST_LEFT)
			_worldNotice = L"친구가 나가서 내 월드로 돌아왔어요";
		else
			_worldNotice = L"내 월드로 돌아왔어요";
	}
	else if (previous.players() != state.players())
	{
		_worldNotice = state.players() > previous.players() ? L"친구가 월드에 들어왔어요" : L"친구가 월드를 떠났어요";
	}
	else return;
	_worldNoticeUntil = ::GetTickCount64() + 2700;
}

void GameScene::SyncHomeDoor(uint32 elapsedMs)
{
	if (_door && elapsedMs < VillageMap::DoorEndMs)
		_door->Sync(elapsedMs);
}

void GameScene::Handle_S_ResidentSteps(const Protocol::S_ResidentSteps& pkt)
{
	if (_streetView && pkt.map_id() == VillageMap::HillVillageId)
	{
		_streetView->Apply(pkt);
		return;
	}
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
	const bool transfer = std::exchange(_changingWorld, false);
	if (!transfer && !revived && _tilemapActor && _mapId == map)
		return;

	_sleep.reset();
	// Carry the open pose across the map change even when the next snapshot
	// arrives in a later network tick.
	const bool crossing = !transfer && !revived && _door && _door->IsMoving() &&
		(VillageMap::IsHomeEntrance(_mapId, map) || VillageMap::IsHomeEntrance(map, _mapId));
	_dialogue.Close();
	_arcade.Close();
	_aquarium.Reset();
	// A transfer keeps the local player, HUD and tilemap. All other actors belong to the old room.
	auto* tm = GET(ResMgr)->CreateTilemap(L"ActiveMap");
	VillageMap::LoadMap(*tm, map);
	_lighting.reset();
	if (_tilemapActor)
	{
		if (auto* shop = dynamic_cast<ShopUI*>(GetUIByName("ShopUI")); shop && shop->IsOpen())
			shop->Close();
		if (revived || transfer)
		{
			// Network dispatch precedes the current frame's outgoing inputs.
			GET(NetMgr)->DiscardPendingActions();
			_menu.Dismiss();
			if (auto* bag = GetUIByName("Inven")) bag->SetVisible(false);
			_quickSlots.Update(nullptr);
			_rewardUntil = 0;
		}
		auto* local = GET(SceneMgr)->GetMyPlayer();
		if (local) local->FishingLine() = {};
		for (const auto layer : _actors)
		{
			for (auto* actor : layer)
			{
				if (actor == local || actor == _tilemapActor)
					continue;
				RemoveActor(actor);
			}
		}
	}
	else
	{
		_tilemapActor = new TilemapActor();
		_tilemapActor->SetLayer(LAYER_BACKGROUND);
		_tilemapActor->SetTilemap(tm);
		AddActor(_tilemapActor);
	}

	_mapId = map;
	_reviveUntil = revived ? ::GetTickCount64() + 2400 : 0;
	_reviveExperienceLost = experienceLost;
	_streetView = GameResources::AddMap(*this, map).streetView;
	_lighting = std::make_unique<DayLighting>(*this, map, _streetView);
	if (crossing)
		SyncHomeDoor(VillageMap::DoorCrossMs);
	const auto& config = VillageMap::Map(map);
	if (config.merchantX >= 0 && config.merchantY >= 0)
	{
		auto* merchant = SpawnObject<StoreNcp>({ config.merchantX, config.merchantY },
			map == VillageMap::HillMarketId ? L"HillCashier" : L"NeutiShop");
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
			Player* player = SpawnObject<Player>(Vec2Int{ info.posx(), info.posy() }, info.character());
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
			event->SetShop(VillageMap::IsMarket(_mapId) ? VillageMap::Map(_mapId).name : L"포션 상점", {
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

bool GameScene::CanGo(Vec2Int cellPos)
{
	for (const auto& [id, resident] : _residents)
	{
		const auto step = resident->ReservedCells();
		if (step && (cellPos == step->first || cellPos == step->second))
			return false;
	}
	return CanEnterCell(cellPos, GetCreatureAt(cellPos));
}

bool GameScene::CanEnterCell(Vec2Int cellPos, Creature* occupant) const
{
	if (_tilemapActor == nullptr)
		return false;

	Tilemap* tm = _tilemapActor->GetTilemap();
	if (tm == nullptr)
		return false;

	const Tile* tile = tm->GetTileAt(cellPos);
	if (!tile) return false;
	if (tile->value == 1 && !(VillageMap::Map(_mapId).IsIce(cellPos.x, cellPos.y) &&
		DayClock::CurrentSeason() == Seasons::Season::Winter))
		return false;

	// Keep entrances and stairs accessible even with a player on the landing.
	if (occupant)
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
			const int32 x = static_cast<int32>(cpos.x / GPixcelWidth);
			const int32 y = static_cast<int32>(cpos.y / GPixcelHeight);
			Vec2Int size = creature->GetSprite()->GetSize();
			const int32 cx = size.x / GPixcelWidth + x - 1;
			const int32 cy = size.y / GPixcelHeight + y - 1;
			if (x <= cellPos.x && cellPos.x <= cx
				&& y <= cellPos.y && cellPos.y <= cy)
				return false;
		}
	}

	return true;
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

void GameScene::ToggleDebugger()
{
	isDebugger = !isDebugger;
	if (!isDebugger)
		_debugGrid.reset();
}
