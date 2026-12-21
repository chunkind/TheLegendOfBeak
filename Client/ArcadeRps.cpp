#include "pch.h"
#include "PlayerArt.h"
#include "QuickSlots.h"
#include "ArcadeRps.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "SceneMgr.h"
#include "ResMgr.h"
#include "SoundMgr.h"
#include "Texture.h"

namespace
{
	constexpr int Left = (GWinSizeX - 448) / 2;
	constexpr int Top = (GWinSizeY - 448) / 2;
	constexpr ULONGLONG RetryMs = 3000;
	constexpr int Buttons[] = { 102, 224, 346 };
	constexpr const wchar_t* Names[] = { L"가위", L"바위", L"보" };
	constexpr COLORREF Ink = RGB(38,31,41), Cream = RGB(255,240,191);
	constexpr COLORREF Gold = RGB(255,213,123), Mint = RGB(134,196,198);
}

bool ArcadeRps::CanPlay(VillageMap::Id map, Vec2Int cell)
{
	return VillageMap::IsArcadeMachine(map, cell.x, cell.y);
}

void ArcadeRps::Open()
{
	// Reopening during a throw waits for the same result.
	if (_pending)
	{
		_phase = Phase::Paying;
		return;
	}
	_paid = false;
	_round = 0;
	_wins = _losses = 0;
	_player = Hand::Rock;
	NextRound();
	if (!ShortOfCash())
		GET(SoundMgr)->Play(L"RpsStart");
}

bool ArcadeRps::ShortOfCash() const
{
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	return !_paid && (!player || player->info.money() < VillageMap::ArcadePrice);
}

int ArcadeRps::DisplayedMoney() const
{
	// Keep the prize hidden until the two hands stop. The wallet is already up to date.
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	const int hidden = _phase == Phase::Rolling ? _reply.reward() : 0;
	return player ? player->info.money() - hidden : 0;
}

void ArcadeRps::SubmitHand()
{
	// Retry a delayed throw with its original match, round and hand.
	if (!_pending)
	{
		if (_round == 0) ++_requestId;
		++_round;
	}
	_pending = true;
	_phase = Phase::Paying;
	_since = ::GetTickCount64();
	Protocol::C_ArcadePlay request;
	request.set_request_id(_requestId);
	request.set_round(_round);
	request.set_hand(static_cast<Protocol::ArcadeHand>(int(_player) + 1));
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_ArcadePlay));
}

void ArcadeRps::OnPlay(const Protocol::S_ArcadePlay& reply)
{
	if (!_pending || reply.request_id() != _requestId || reply.round() != _round)
		return;

	_pending = false;
	// Apply the authoritative balance even if Esc closed the cabinet during the throw.
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player)
		return;
	player->info.set_money(reply.money());
	if (_phase != Phase::Paying)
		return;

	if (!reply.success() || reply.cpu_hand() < Protocol::ARCADE_SCISSORS || reply.cpu_hand() > Protocol::ARCADE_PAPER)
	{
		_phase = Phase::Declined;
		return;
	}
	_paid = true;
	_reply = reply;
	Roll();
}

void ArcadeRps::Roll()
{
	_phase = Phase::Rolling;
	_since = ::GetTickCount64();
	GET(SoundMgr)->Play(L"RpsRoll");
}

void ArcadeRps::NextRound()
{
	_phase = Phase::Choose;
	_since = ::GetTickCount64();
}

void ArcadeRps::Reveal()
{
	_cpu = static_cast<Hand>(int(_reply.cpu_hand()) - 1);
	_wonRound = int(_reply.wins()) > _wins;
	_wins = int(_reply.wins());
	_losses = int(_reply.losses());
	_phase = Phase::Result;
	_since = ::GetTickCount64();
	GET(SoundMgr)->Play(_wonRound ? L"RpsWin" : _player == _cpu ? L"RpsDraw" : L"RpsLose");
}

void ArcadeRps::Update()
{
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	if (down(KeyType::Esc))
	{
		Close();
		return;
	}

	const bool confirm = down(KeyType::SpaceBar) || down(KeyType::Enter);
	if (_phase == Phase::Paying)
	{
		if (confirm && ::GetTickCount64() - _since >= RetryMs)
			SubmitHand();
		return;
	}
	if (_phase == Phase::Rolling)
	{
		if (::GetTickCount64() - _since >= 600)
			Reveal();
		return;
	}
	if (_phase == Phase::Result)
	{
		if (confirm)
		{
			if (Finished()) Open();
			else NextRound();
		}
		return;
	}
	if (_phase != Phase::Choose || ShortOfCash())
		return;

	int choice = -1;
	if (down(KeyType::KEY_1)) choice = 0;
	else if (down(KeyType::KEY_2)) choice = 1;
	else if (down(KeyType::KEY_3)) choice = 2;
	else if (down(KeyType::LeftMouse) && input->IsMouseInViewport())
	{
		const auto pos = input->GetMousePos();
		for (int i = 0; i < 3; ++i)
		{
			const int cx = Left + Buttons[i];
			const RECT button{ cx-44, Top+328, cx+44, Top+403 };
			if (::PtInRect(&button, pos)) choice = i;
		}
	}
	else if (down(KeyType::Left) || down(KeyType::A))
		_player = static_cast<Hand>((int(_player) + 2) % 3);
	else if (down(KeyType::Right) || down(KeyType::D))
		_player = static_cast<Hand>((int(_player) + 1) % 3);

	if (choice >= 0) _player = static_cast<Hand>(choice);
	if (choice >= 0 || confirm)
		SubmitHand();
}

void ArcadeRps::RenderHint(HDC dc)
{
	constexpr float cx = GWinSizeX / 2.f, cy = float(QuickSlots::HintY);
	const auto align = ::SetTextAlign(dc, TA_CENTER | TA_TOP);
	Utils::DrawRectAlpha(dc, { cx, cy }, 248, 34, Ink, 224);
	Utils::DrawRectColored(dc, { cx-83, cy }, 60, 24, Cream);
	Utils::DrawText(dc, { cx-83, cy-10 }, L"Space", true, 15, Ink);
	Utils::DrawText(dc, { cx+35, cy-11 }, std::format(L"가위바위보  {}원", VillageMap::ArcadePrice), true, 16, Cream);
	::SetTextAlign(dc, align);
}

void ArcadeRps::Render(HDC dc) const
{
	auto* atlas = GET(ResMgr)->GetTexture(L"ArcadeRps");
	if (!atlas) return;
	const auto saved = ::SaveDC(dc);
	Utils::DrawRectAlpha(dc, { GWinSizeX/2.f, GWinSizeY/2.f }, GWinSizeX, GWinSizeY, Ink, 168);
	::SetTextAlign(dc, TA_CENTER | TA_TOP);
	// All regions in ui_rps_a are drawn at native resolution.
	auto draw = [&](int x, int y, int sx, int sy, int w, int h) {
		const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		::AlphaBlend(dc, Left+x, Top+y, w,h, atlas->GetDC(), sx,sy,w,h, blend);
	};
	auto label = [&](int x, int y, const wchar_t* text, int size, COLORREF color) {
		Utils::DrawText(dc, { float(Left+x), float(Top+y) }, text, true, size, color);
	};

	const auto now = ::GetTickCount64();
	const int ms = int((now - _since) % 60000);
	const bool result = _phase == Phase::Result;
	const bool rolling = _phase == Phase::Rolling;
	const bool win = result && _wonRound;
	const bool loss = result && !_wonRound && _player != _cpu;
	draw(0,0,0,0,448,448);
	for (int i = 0; i < 18; ++i)
	{
		if ((i + now / (rolling ? 55 : 150)) % 3 != 0) continue;
		draw(16+i*24, 8, 336,448,8,8);
		draw(424-i*24, 65, 336,448,8,8);
	}

	const auto* playerName = PlayerArt::Name(PlayerArt::Selected());
	label(70,104,playerName,17,Cream);
	label(374,104,L"오락기",17,Cream);
	for (int i = 0; i < Goal; ++i)
	{
		draw(98+i*24,104, i < _wins ? 312 : 288,448,24,24);
		draw(317-i*24,104, i < _losses ? 312 : 288,448,24,24);
	}
	label(224,105,L"3선승제",15,Gold);

	const int step = int(now / (rolling ? 65 : 145));
	const int cpu = result ? int(_cpu) : step % 3;
	constexpr int bob[] = { 0, -2, -3, -2, 0, 2, 3, 2 };
	const int bounce = result ? 0 : bob[step % 8];
	const int jump = ms < 300 ? (150 - abs(150 - ms)) / 30 : 0;
	draw(66,138 + bounce - (win ? jump : 0),96*int(_player),448,96,112);
	draw(286,138 - bounce - (loss ? jump : 0),96*cpu,560,96,112);
	if (win || loss)
		draw(win ? 162 : 382,143,352,448,32,32);
	label(114,248,Names[int(_player)],16,win ? Gold : Cream);
	label(334,248,result ? Names[cpu] : L"?",16,loss ? Gold : Cream);

	const bool paying = _phase == Phase::Paying;
	const bool retry = paying && now - _since >= RetryMs;
	const bool broke = !paying && ShortOfCash();
	const bool blocked = broke || _phase == Phase::Declined;
	wstring status = std::format(L"3승을 거두면 상금 {}원!", VillageMap::ArcadePrize);
	if (broke) status = std::format(L"돈이 부족해요. {}원이 필요해요", VillageMap::ArcadePrice);
	else if (blocked) status = L"오락기 앞에서 다시 시도해 주세요";
	else if (paying) status = retry ? L"서버 응답이 늦어지고 있어요" : _round == 1 ? L"동전을 넣는 중…" : L"승부를 확인하는 중…";
	else if (!_paid) status = std::format(L"첫 손에 {}원 · 3승 상금 {}원", VillageMap::ArcadePrice, VillageMap::ArcadePrize);
	else if (rolling) status = ms < 200 ? L"가위!" : ms < 400 ? L"바위!" : L"보!";
	if (result)
	{
		if (Finished()) status = win ? std::format(L"{}의 승리!  +{}원", playerName, _reply.reward()) : L"오락기의 최종 승리!";
		else status = win ? L"이겼다!" : loss ? L"아깝다, 졌어!" : L"비겼다!";
	}
	label(224,274,status.c_str(),blocked ? 18 : 20,loss ? Mint : Gold);

	for (int i = 0; i < 3; ++i)
	{
		const bool selected = i == int(_player);
		const int x = Buttons[i];
		if (selected) draw(x-48,325,288,672,96,64);
		draw(x-48,325 + (selected && rolling ? 4 : 0),96*i,672,96,64);
		label(x,379,Names[i],16,Ink);
	}
	const wchar_t* help = L"1·2·3  내기    ←→  선택    Space  결정    Esc  나가기";
	if (retry) help = L"Space  다시 확인       Esc  나가기";
	else if (blocked || paying || rolling) help = L"Esc  나가기";
	else if (result) help = Finished() ? L"Space  다시 도전       Esc  나가기" : L"Space  계속하기       Esc  나가기";
	label(224,410,help,15,Cream);
	::RestoreDC(dc, saved);
}
