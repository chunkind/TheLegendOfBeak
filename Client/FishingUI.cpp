#include "pch.h"
#include "FishingUI.h"
#include "MyPlayer.h"
#include "InputMgr.h"
#include "SceneMgr.h"
#include "NetMgr.h"
#include "ClientPacketHandler.h"
#include "QuickSlots.h"
#include "UI.h"
#include "PlayerPage.h"
#include "../Common/Fishing.h"
#include "../Common/DayClock.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr auto Ink = RGB(38,31,41), Cream = RGB(255,240,191), Gold = RGB(255,213,123);
	constexpr auto Jade = RGB(31,69,63), Red = RGB(237,101,80), Water = RGB(134,196,198);
	constexpr uint64 ResultMs = 2300;

	void Fill(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		const RECT r{ x,y,x+w,y+h };
		::SetDCBrushColor(dc, color);
		::FillRect(dc, &r, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	// Pixel ends and a one-pixel border to match the small HUD icons.
	void Panel(HDC dc, int x, int y, int w, int h, COLORREF trim)
	{
		Fill(dc,x+2,y,w-4,h,Ink);
		Fill(dc,x,y+2,w,h-4,Ink);
		Fill(dc,x+2,y+1,w-4,h-2,trim);
		Fill(dc,x+1,y+2,w-2,h-4,trim);
		Fill(dc,x+2,y+2,w-4,h-4,Jade);
	}

	void Text(HDC dc, int x, int y, const wstring& text, COLORREF color, int size = 14)
	{
		Utils::DrawText(dc, { float(x),float(y) }, text, true, size, color);
	}

	constexpr int BaitCount = int(std::size(Fishing::Baits));
	constexpr int ThrowButton = BaitCount, CloseButton = ThrowButton+1;
	constexpr RECT ThrowRect{ 306,248,450,292 }, CloseRect{ 430,12,462,44 };

	RECT BaitRect(int index)
	{
		const int x = 30+142*index;
		return { x,106,x+136,224 };
	}

	int TackleHit()
	{
		auto* input = GET(InputMgr);
		if (!input->IsMouseInViewport()) return -1;
		auto point = input->GetMousePos();
		point.x -= PaperUI::Left;
		point.y -= PaperUI::Top;
		if (::PtInRect(&ThrowRect,point)) return ThrowButton;
		if (::PtInRect(&CloseRect,point)) return CloseButton;
		for (int i=0; i<BaitCount; ++i)
		{
			const auto rect = BaitRect(i);
			if (::PtInRect(&rect,point)) return i;
		}
		return -1;
	}

	uint32 Owned(const MyPlayer& player, Protocol::ITEM_TYPE type)
	{
		for (const auto& stack : player.GetInventory())
			if (stack.item_type() == type) return stack.count();
		return 0;
	}

	void Send(Protocol::FishAction action, uint64 cast, Dir facing,
		Protocol::ITEM_TYPE bait = Protocol::ITEM_TYPE_NONE)
	{
		Protocol::C_Fish request;
		request.set_action(action);
		request.set_cast_id(cast);
		request.set_dir(facing);
		request.set_bait(bait);
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_Fish));
	}
}

bool FishingUI::Update(MyPlayer& player)
{
	const auto now = ::GetTickCount64();
	if (_pendingUntil > now) return true;

	auto* keys = GET(InputMgr);
	const bool cast = keys->GetButtonDown(KeyType::F);
	if (_choosing)
	{
		if (player.info.state() != IDLE) _choosing = false;
		else UpdateTackle(player);
		return true;
	}
	if (!Active())
	{
		if (!cast || player.info.state() != IDLE) return false;
		const auto here = player.GetCellPos();
		Fishing::Spot spot{};
		if (!Fishing::FindSpot(player.info.map_id(),here.x,here.y,player.info.dir(),spot))
		{
			_line.Clear();
			_line.set_phase(Protocol::FISH_NO_WATER);
			_received = now;
			return true;
		}
		_choosing = true;
		_pressed = -1;
		// Keep the last bait while it is available, but never spend it on opening.
		if (!Owned(player,Fishing::Baits[_bait]))
			for (int i=0; i<BaitCount; ++i)
				if (Owned(player,Fishing::Baits[i])) { _bait = i; break; }
		return true;
	}

	// Own the hotkeys through the frame that resolves a strike. Space must
	// never also start a punch, a conversation or an arrow shot.
	auto move = [keys](KeyType k) { return keys->GetButtonDown(k) || keys->GetButton(k); };
	if (cast || keys->GetButtonDown(KeyType::Esc) ||
		move(KeyType::W) || move(KeyType::A) || move(KeyType::S) || move(KeyType::D))
		Send(Protocol::FISH_CANCEL, _line.cast_id(), _line.dir());
	else if (keys->GetButtonDown(KeyType::SpaceBar))
		Send(_line.phase() == Protocol::FISH_BITE ? Protocol::FISH_REEL : Protocol::FISH_REEL_EARLY,
			_line.cast_id(), _line.dir());
	else
		return true;
	_pendingUntil = now + 3000;
	return true;
}

void FishingUI::UpdateTackle(MyPlayer& player)
{
	auto* keys = GET(InputMgr);
	auto down = [&](KeyType key) { return keys->GetButtonDown(key); };
	const int hit = TackleHit();
	if (down(KeyType::LeftMouse)) _pressed = hit;
	const bool release = keys->GetButtonUp(KeyType::LeftMouse);
	const int click = release && _pressed == hit ? hit : -1;
	if (release) _pressed = -1;
	if (down(KeyType::Esc) || click == CloseButton)
	{
		_choosing = false;
		return;
	}
	if (down(KeyType::A) || down(KeyType::Left)) _bait = (_bait+BaitCount-1)%BaitCount;
	if (down(KeyType::D) || down(KeyType::Right)) _bait = (_bait+1)%BaitCount;
	if (click >= 0 && click < BaitCount) _bait = click;
	if (!down(KeyType::F) && !down(KeyType::SpaceBar) && !down(KeyType::Enter) && click != ThrowButton)
		return;
	const auto bait = Fishing::Baits[_bait];
	if (!Owned(player,Protocol::ITEM_TYPE_ROD) || !Owned(player,bait)) return;
	Send(Protocol::FISH_CAST,0,player.info.dir(),bait);
	_choosing = false;
	_pendingUntil = ::GetTickCount64()+3000;
}

void FishingUI::Receive(const Protocol::S_Fish& state, const MyPlayer* owner)
{
	// The public catch animation precedes the owner's private journal snapshot.
	if (owner && state.phase() == Protocol::FISH_CAUGHT)
	{
		_lastCatch = state.item();
		const auto* prior = owner->FindFish(_lastCatch);
		_milestone = !prior ? L"도감에 첫 등록!" :
			!prior->best_cm() ? L"첫 길이 기록!" :
			state.length_cm() > prior->best_cm() ? L"최대 길이 갱신!" : nullptr;
	}
	_received = ::GetTickCount64();
	_pendingUntil = 0;
	// Reconstruct age even when joining mid-cast or receiving a bonus update.
	// Only the server's bite packet opens the strike window.
	if (state.wait_ms() && (state.phase() == Protocol::FISH_WAIT || state.phase() == Protocol::FISH_BITE))
	{
		const uint64 duration = uint64(state.wait_ms()) + state.rise_ms() +
			(state.phase() == Protocol::FISH_BITE ? Fishing::BiteMs : 0);
		const uint64 age = duration - (std::min)(duration, uint64(state.remaining_ms()));
		_castAt = _received - (std::min)(_received, age);
	}
	else if (_line.cast_id() != state.cast_id())
		_castAt = _received;
	_line = state;
}

bool FishingUI::Rising(uint64 now) const
{
	return _line.phase() == Protocol::FISH_WAIT && _line.rise_ms() && CastAge(now) >= _line.wait_ms();
}

void FishingUI::Render(HDC dc, Vec2 position, bool local) const
{
	const bool caught = _line.phase() == Protocol::FISH_CAUGHT;
	if (!Active() && !caught) return;
	const auto now = ::GetTickCount64();
	const auto elapsed = now - _received;
	if (caught && elapsed > 1350) return;

	const auto camera = GET(SceneMgr)->GetCameraPos();
	const int left = GWinSizeX / 2 - int(camera.x), top = GWinSizeY / 2 - int(camera.y);
	const int x = int(position.x) + left, y = int(position.y) + top;
	if (x < -120 || y < -120 || x > GWinSizeX+120 || y > GWinSizeY+120) return;
	const auto oldBrush = ::GetDCBrushColor(dc);
	const bool bite = _line.phase() == Protocol::FISH_BITE;
	const auto dir = _line.dir();
	const int side = dir == DIR_LEFT ? -1 : 1;
	const int hx = x + side * 10, hy = y - 6;
	const int tx = left + _line.x()*GPixcelWidth + GPixcelWidth/2;
	const int ty = top + _line.y()*GPixcelHeight + GPixcelHeight/2;
	const double motion = (std::min)(1., (caught ? double(elapsed) : double(CastAge(now))) / 320.);
	const double reach = caught ? 1.-motion : motion;
	const int bx = hx + int((tx-hx)*reach);
	const int by = hy + int((ty-hy)*reach - 156.*motion*(1.-motion));
	if (caught)
	{
		// Keep the fish beside the hand, clear of anglers in the next row.
		UI::DrawItemIcon(dc, _line.item(), bx-16+int(23*side*motion), by-16-int(16*motion));
		::SetDCBrushColor(dc,oldBrush);
		return;
	}

	const auto age = CastAge(now);
	const int bob = int(std::sin(double(age%3600)*.003491) * 1.6);
	// Expose the striped stem as the fish lifts the float. Reserve the last
	// few pixels and the signal for the server's strike window.
	const bool rising = Rising(now);
	int raised = 0;
	if (bite)
		raised = 12 + bob;
	else if (rising)
	{
		const uint64 riseMs = _line.rise_ms();
		raised = int(9 * (std::min)(age - _line.wait_ms(), riseMs) / riseMs);
	}
	const int floatY = by + (rising || bite ? -raised : bob);
	if (_line.ice())
	{
		for (int j=-5; j<=5; ++j)
		{
			const int r = 12 - j*j/3;
			Fill(dc,tx-r,ty+j,2*r+1,1,j<0 ? RGB(75,128,151) : Cream);
			if (abs(j)<5) Fill(dc,tx-r+2,ty+j,r*2-3,1,RGB(40,89,100));
		}
	}
	if (motion >= 1.)
	{
		const int r = 6 + int((age / (bite ? 52 : 118)) % 7);
		for (int sign : { -1,1 })
		{
			Fill(dc,bx+sign*r-1,by,3,1,Water);
			Fill(dc,bx+sign*(r-2)-1,by+2,3,1,Cream);
			Fill(dc,bx+sign*(r-4)-2,by-2,5,1,Water);
		}
		Fill(dc,bx-3,by+3,7,1,Water);
	}
	const int span = dir == DIR_DOWN ? 26 : dir == DIR_UP ? 16 : 42;
	const int lift = dir == DIR_DOWN ? -31 : dir == DIR_UP ? 44 : 23;
	const int tipX = hx + side*int(span*reach);
	const int tipY = hy - 47 + int(reach*(47-lift)) + bob - raised/3;
	const auto pen = ::SelectObject(dc,::GetStockObject(DC_PEN));
	const auto oldPen = ::SetDCPenColor(dc,_line.ice() ? RGB(54,86,108) : RGB(208,220,202));
	::MoveToEx(dc,tipX,tipY,nullptr);
	for (int i=1; i<=8; ++i)
		::LineTo(dc,tipX+(bx-tipX)*i/8,tipY+(floatY-7-tipY)*i/8+i*(8-i)/3);

	// Bamboo shaft, ferrules and a wrapped grip.
	for (int offset : { -1,1,0 })
	{
		::SetDCPenColor(dc,offset ? Ink : Gold);
		const bool vertical = abs(tipX-hx) < abs(tipY-hy);
		const int dx = vertical ? offset : 0, dy = vertical ? 0 : offset;
		::MoveToEx(dc,hx+dx,hy+dy,nullptr);
		::LineTo(dc,tipX+dx,tipY+dy);
	}
	::SetDCPenColor(dc,oldPen);
	::SelectObject(dc,pen);
	for (int i : { 1,4,7 })
		Fill(dc,hx+(tipX-hx)*i/9-1,hy+(tipY-hy)*i/9-1,3,2,i==1 ? Red : RGB(132,80,62));
	Fill(dc,hx-2,hy-2,5,5,Ink);
	Fill(dc,hx-1,hy-1,3,3,RGB(252,189,134));

	if (raised)
	{
		Fill(dc,bx-1,floatY,3,raised,Ink);
		for (int dy=0; dy<raised; ++dy)
			Fill(dc,bx,floatY+dy,1,1,dy/3%2 ? Gold : Cream);
	}
	Fill(dc,bx-1,floatY-12,3,11,Ink);
	Fill(dc,bx,floatY-12,1,5,Gold);
	Fill(dc,bx-3,floatY-7,7,7,Ink);
	Fill(dc,bx-2,floatY-7,5,3,local ? Red : RGB(55,140,178));
	Fill(dc,bx-2,floatY-4,5,3,Cream);
	Fill(dc,bx-1,floatY-6,1,2,RGB(255,246,227));
	if (bite)
	{
		// Keep the signal beside the raised float, clear of the angler.
		const int signal = bx + side*24;
		const int high = floatY - 18 - int((age/130)%2)*3;
		Panel(dc,signal-9,high,18,23,local ? Gold : Water);
		Fill(dc,signal-2,high+4,5,9,local ? Gold : Water);
		Fill(dc,signal-1,high+16,3,3,Cream);
		for (int sign : { -1,1 })
		{
			Fill(dc,bx+sign*8-1,by-8,2,4,Cream);
			Fill(dc,bx+sign*11,by-12,2,2,Water);
		}
	}
	::SetDCBrushColor(dc,oldBrush);
}

void FishingUI::RenderTackle(HDC dc, const MyPlayer& player, bool storm, bool rain) const
{
	const int saved = ::SaveDC(dc);
	if (!saved) return;
	::OffsetViewportOrgEx(dc,PaperUI::Left,PaperUI::Top,nullptr);
	::SetTextAlign(dc,TA_CENTER | TA_TOP);
	const int hit = TackleHit();
	const auto bait = Fishing::Baits[_bait];
	const bool ice = DayClock::CurrentSeason() == Seasons::Season::Winter;
	const bool rod = Owned(player,Protocol::ITEM_TYPE_ROD) > 0;
	const bool ready = rod && Owned(player,bait);
	constexpr auto brown = PaperUI::Umber, ink = PaperUI::Ink, green = PaperUI::Jade;
	UI::DrawSprite(dc,L"Shop",0,0);
	UI::DrawSprite(dc,_pressed == CloseButton && hit == CloseButton ? L"UI_X_Press" : L"Ui_X",
		CloseRect.left,CloseRect.top);
	Text(dc,240,13,ice ? L"얼음낚시 준비" : L"낚시 준비",ink,22);

	UI::DrawItemIcon(dc,Protocol::ITEM_TYPE_ROD,39,63);
	Text(dc,135,68,rod ? Fishing::Name(Protocol::ITEM_TYPE_ROD) : L"낚싯대 없음",rod ? ink : brown,16);
	Text(dc,217,68,L"+",brown,16);
	UI::DrawItemIcon(dc,bait,239,65);
	Text(dc,313,68,Fishing::Name(bait),ink,16);
	Text(dc,406,69,ice ? L"얼음낚시" : storm ? L"폭우" : rain ? L"비" : L"강낚시",green,14);

	for (int i=0; i<BaitCount; ++i)
	{
		const auto rect = BaitRect(i);
		const int x = rect.left, y = rect.top, cx = x+68;
		const auto type = Fishing::Baits[i];
		const auto count = Owned(player,type);
		const bool selected = i == _bait;
		const auto accent = selected ? Gold : brown;
		Fill(dc,x,y,136,118,selected ? ink : brown);
		Fill(dc,x+1,y+1,134,116,selected ? Gold : Cream);
		Fill(dc,x+2,y+2,132,114,selected ? green : hit == i ? Gold : RGB(249,223,172));
		UI::DrawItemIcon(dc,type,cx-16,y+5);
		Text(dc,cx,y+36,Fishing::Name(type),selected ? Cream : ink,16);
		Text(dc,cx,y+56,count ? std::format(L"{}개",count) : L"보유 없음",accent,13);
		Fill(dc,x+14,y+76,108,1,selected ? Water : RGB(210,164,111));
		// Derive the two ordinary species from the same table the server rolls.
		const auto first = Fishing::RegularSpecies(type,ice,rain,1);
		const auto last = Fishing::RegularSpecies(type,ice,rain,100);
		Text(dc,cx,y+78,std::format(L"{} · {}",Fishing::Name(first),Fishing::Name(last)),selected ? Cream : green,14);
		Text(dc,cx,y+96,std::format(L"쏘가리 {}%",Fishing::MandarinPercent(type)),accent,13);
	}

	const auto* hint = !rod ? L"낚싯대가 필요해요." : !ready ? L"이 미끼가 없어요." :
		storm ? L"폭우에만 번개장어가 나타나요!" :
		ice && bait == Protocol::ITEM_TYPE_WORM ? L"겨울 빙어가 좋아하는 미끼예요." :
		rain && bait != Protocol::ITEM_TYPE_DOUGH ? L"비가 오면 메기가 잘 물어요." : L"한 번 던질 때 미끼 한 개를 써요.";
	Text(dc,162,250,hint,ready ? green : brown,15);
	Text(dc,162,274,ready ? L"친구와 함께 낚으면 쏘가리 확률 3배" : L"큰 다리 북서쪽 낚시용품점에서 팔아요.",brown,13);
	UI::DrawSprite(dc,!ready ? L"ShopBuyDisabled" : hit == ThrowButton && _pressed == hit ?
		L"ShopBuyPressed" : L"ShopBuy",ThrowRect.left,ThrowRect.top);
	Text(dc,344,259,L"던지기",Cream,16);
	Text(dc,410,259,L"F",ink,16);
	Text(dc,240,307,L"←→  미끼 선택     F / Space  던지기     Esc  닫기",brown,15);
	::RestoreDC(dc,saved);
}

void FishingUI::RenderHint(HDC dc, MyPlayer& player) const
{
	const auto now = ::GetTickCount64();
	const auto here = player.GetCellPos();
	const auto map = player.info.map_id();
	const auto phase = _line.phase();
	const bool bite = phase == Protocol::FISH_BITE;
	const bool shop = Fishing::AtShop(map, here.x, here.y);
	const bool recent = _received && now - _received < ResultMs;
	const bool caught = recent && phase == Protocol::FISH_CAUGHT;
	wstring waitText;
	const wchar_t* hint = nullptr;
	if (shop)
		hint = L"[Space]  낚시용품   ·   낚싯대·미끼·물고기 밥 구매 / 물고기 판매";
	else if (bite)
		hint = L"찌가 올랐다!     [Space]  낚아채기";
	else if (Rising(now))
		hint = L"찌가 올라오는 중…   끝까지 기다려!";
	else if (Active())
	{
		waitText = std::format(L"{}{}   ·   입질을 기다리는 중     [Esc]  접기",
			_line.ice() ? L"얼음낚시 · " : L"", Fishing::Name(_line.bait()));
		hint = waitText.c_str();
	}
	else if (recent)
	{
		switch (phase)
		{
		case Protocol::FISH_EARLY: hint = L"너무 빨랐어!   찌가 다 올라오면 Space를 눌러 봐."; break;
		case Protocol::FISH_MISSED: hint = L"놓쳤다!     [F]  미끼 고르기"; break;
		case Protocol::FISH_FULL: hint = L"가방에 빈자리가 없어."; break;
		case Protocol::FISH_NO_WATER: hint = L"물가로 조금 더 다가가 봐."; break;
		case Protocol::FISH_NO_BAIT: hint = L"미끼가 부족해. 낚시용품점에서 사 올 수 있어."; break;
		case Protocol::FISH_SAVE_FAILED: hint = L"낚시 기록을 저장하지 못했어. 다시 시도해 봐."; break;
		case Protocol::FISH_NO_ROD: hint = L"낚싯대는 느티나무 마을 큰 다리 북서쪽 ‘낚시용품’에서 살 수 있어."; break;
		default: break;
		}
	}
	if (!hint && !caught)
	{
		Fishing::Spot spot{};
		if (!map || !Fishing::FindSpot(map, here.x, here.y, player.info.dir(), spot)) return;
		if (!Owned(player,Protocol::ITEM_TYPE_ROD))
			hint = L"낚싯대 300원   ·   느티나무 마을 큰 다리 북서쪽  ‘낚시용품’";
		else
			hint = DayClock::CurrentSeason() == Seasons::Season::Winter ?
				L"[F]  얼음낚시 · 미끼 선택" : L"[F]  낚시 준비 · 미끼 선택";
	}

	constexpr int cx = GWinSizeX/2, cy = QuickSlots::HintY;
	const auto oldBrush = ::GetDCBrushColor(dc);
	const auto align = ::SetTextAlign(dc,TA_CENTER | TA_TOP);
	if (caught && !shop)
	{
		const bool rare = _line.item() == Protocol::ITEM_TYPE_STORM_EEL;
		if (_milestone || rare)
		{
			const int half = rare ? 142 : 112;
			Panel(dc,cx-half,cy-48,half*2,26,Gold);
			Text(dc,cx,cy-44,std::format(L"{}{}    [B] 낚시 도감",
				rare ? L"희귀종!  " : L"", _milestone ? _milestone : L""),Gold,13);
		}
		Panel(dc,cx-151,cy-21,302,42,Gold);
		UI::DrawItemIcon(dc,_line.item(),cx-140,cy-14);
		Text(dc,cx+14,cy-11,std::format(L"{}  {}cm   ·   매입가 {}원",
			Fishing::Name(_line.item()), _line.length_cm(), Fishing::Price(_line.item())),rare ? Gold : Cream,15);
	}
	else
	{
		int width = 36;
		for (const wchar_t* ch = hint; *ch; ++ch)
			width += *ch > 127 ? 15 : 8;
		if (bite) width = 302;
		Panel(dc,cx-width/2,cy-17,width,34,bite ? Gold : Water);
		Text(dc,cx,cy-(bite ? 13 : 10),hint,bite ? Gold : Cream);
		if (bite)
		{
			const auto until = _received + _line.remaining_ms();
			const auto remaining = until > now ? until-now : 0;
			Fill(dc,cx-132,cy+8,264,4,Ink);
			Fill(dc,cx-132,cy+8,int(264*remaining/Fishing::BiteMs),4,Gold);
		}
	}
	if (Active() && _line.together())
	{
		Panel(dc,cx-108,cy-44,216,26,Gold);
		Text(dc,cx,cy-40,L"함께 낚시 중   ·   쏘가리 확률 3배",Gold,13);
	}
	::SetTextAlign(dc,align);
	::SetDCBrushColor(dc,oldBrush);
}
