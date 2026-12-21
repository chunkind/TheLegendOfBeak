#include "pch.h"
#include "AquariumUI.h"
#include "AquariumArt.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "PlayerPage.h"
#include "SceneMgr.h"
#include "UI.h"
#include "../Common/Aquarium.h"
#include "../Common/DayClock.h"
#include "../Common/Fishing.h"

using namespace PaperUI;

namespace
{
	constexpr int SpeciesCount = int(std::size(Fishing::Species));
	constexpr int Columns = Aquarium::Capacity;
	static_assert(Columns == 3 && SpeciesCount == Columns * 2);
	constexpr int Action = SpeciesCount, Cancel = Action+1, Exit = Cancel+1;
	constexpr RECT ActionRect{ 306,248,450,292 }, CancelRect{ 338,303,450,340 }, CloseRect{ 430,12,462,44 };
	constexpr COLORREF Cream = RGB(255,240,191), Rust = RGB(164,56,39), Faded = RGB(135,104,82);

	RECT Cell(int i, bool choosing)
	{
		const int x = 30 + 142*(i%Columns);
		const int y = choosing ? 186 + 58*(i/Columns) : 181;
		return { x, y, x + 136, y + (choosing ? 44 : 50) };
	}

	const Protocol::InventoryItem* InBag(Protocol::ITEM_TYPE type)
	{
		if (const auto* player = GET(SceneMgr)->GetMyPlayer())
			for (const auto& stack : player->GetInventory())
				if (stack.item_type() == type && stack.count()) return &stack;
		return nullptr;
	}

	void Frame(HDC dc, RECT rect, bool selected, bool hover)
	{
		const int x = rect.left, y = rect.top, h = rect.bottom - rect.top;
		Fill(dc,x,y,136,h,selected ? Ink : hover ? Umber : RGB(202,152,100));
		Fill(dc,x+1,y+1,134,h-2,selected ? Gold : RGB(255,248,220));
		Fill(dc,x+2,y+2,132,h-4,selected ? Jade : hover ? Gold : RGB(249,223,172));
	}

	void Growth(HDC dc, int x, int y, int growth)
	{
		// Three small heart shapes in the same red as the HP indicator.
		for (int i=0; i<Aquarium::MaxGrowth; ++i, x+=15)
		{
			const bool full = i < growth;
			const auto edge = full ? RGB(109,39,44) : RGB(154,110,76);
			const auto inside = full ? RGB(237,83,66) : Cream;
			Fill(dc,x+1,y,4,1,edge);
			Fill(dc,x+6,y,4,1,edge);
			Fill(dc,x,y+1,11,4,edge);
			Fill(dc,x+1,y+1,4,1,inside);
			Fill(dc,x+6,y+1,4,1,inside);
			Fill(dc,x+1,y+2,9,3,inside);
			for (int j=1; j<=5; ++j)
			{
				Fill(dc,x+j,y+4+j,11-2*j,1,edge);
				if (j<5) Fill(dc,x+j+1,y+4+j,9-2*j,1,inside);
			}
			if (full) Fill(dc,x+2,y+2,2,1,Cream);
		}
	}
}

AquariumUI::AquariumUI()
{
	auto font = [](int height, const wchar_t* face) {
		return ::CreateFontW(-height,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,face);
	};
	// Stretch one solid pixel instead of creating a new screen-sized bitmap every frame.
	const DWORD color = 0x13101a;
	_shade = ::CreateCompatibleDC(nullptr);
	_pixel = ::CreateBitmap(1,1,1,32,&color);
	if (_shade && _pixel) ::SelectObject(_shade,_pixel);
	_title = font(22,L"Gungsuh");
	_body = font(17,L"Malgun Gothic");
	_detail = font(15,L"Malgun Gothic");
}

AquariumUI::~AquariumUI()
{
	if (_shade) ::DeleteDC(_shade);
	if (_pixel) ::DeleteObject(_pixel);
	::DeleteObject(_title);
	::DeleteObject(_body);
	::DeleteObject(_detail);
}

const Protocol::AquariumFish* AquariumUI::At(int slot) const
{
	for (const auto& fish : _tank.fish())
		if (fish.slot() == static_cast<uint32>(slot)) return &fish;
	return nullptr;
}

bool AquariumUI::FedToday() const
{
	return _tank.has_last_fed_day() && _tank.last_fed_day() == DayClock::WorldMillis() / DayClock::DayMs;
}

void AquariumUI::Reset()
{
	Close();
	_tank.Clear();
	_ready = _pending = false;
	_readOnly = true;
	_fedAt = 0;
}

void AquariumUI::Show(Page page)
{
	_page = page;
	_hot = _pressed = -1;
	_notice = nullptr;
}

void AquariumUI::Open()
{
	_open = true;
	Show(Page::Tank);
	_slot = 0;
	for (int i=0; i<Columns; ++i)
		if (!At(i)) { _slot = i; break; }
}

void AquariumUI::Receive(const Protocol::S_Aquarium& packet)
{
	// Map updates apply even when the overlay is closed. Never change the bag locally.
	_tank = packet.tank();
	_ready = true;
	_readOnly = packet.read_only();
	_pending = false;
	if (packet.result() == Protocol::TANK_FED) _fedAt = ::GetTickCount64();
	if (!_open) return;

	Show(Page::Tank);
	_noticeUntil = ::GetTickCount64() + 2200;
	switch (packet.result())
	{
	case Protocol::TANK_ADDED: _notice = L"어항에 새 식구가 생겼어요."; break;
	case Protocol::TANK_TAKEN: _notice = L"가방으로 옮겼어요."; break;
	case Protocol::TANK_FED: _notice = L"물고기들이 먹이를 먹어요!"; break;
	case Protocol::TANK_ALREADY_FED: _notice = L"오늘은 이미 먹이를 줬어요."; break;
	case Protocol::TANK_INVALID: _notice = L"어항과 가방을 확인해 주세요."; break;
	case Protocol::TANK_NO_FOOD: _notice = L"물고기 밥이 없어요."; break;
	case Protocol::TANK_SAVE_FAILED: _notice = L"어항을 저장하지 못했어요."; break;
	default: break;
	}
}

void AquariumUI::Send(Protocol::AquariumAction action, Protocol::ITEM_TYPE item)
{
	Protocol::C_Aquarium request;
	request.set_action(action);
	if (action != Protocol::AQUARIUM_FEED)
	{
		request.set_slot(_slot);
		request.set_item(item);
	}
	_pending = true;
	_pressed = -1;
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_Aquarium));
}

void AquariumUI::Update()
{
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	if (down(KeyType::Esc))
	{
		if (_page == Page::Tank || _pending) Close();
		else Show(Page::Tank);
		return;
	}

	const bool choosing = _page == Page::Choose;
	const bool manage = _ready && !_readOnly && !_pending;
	auto mouse = input->GetMousePos();
	mouse.x -= Left;
	mouse.y -= Top;
	_hot = -1;
	if (input->IsMouseInViewport())
	{
		if (::PtInRect(&CloseRect,mouse)) _hot = Exit;
		else if (manage)
		{
			if (_page != Page::Tank && ::PtInRect(&CancelRect,mouse)) _hot = Cancel;
			else if (!choosing && ::PtInRect(&ActionRect,mouse)) _hot = Action;
			else if (_page != Page::Take)
				for (int i=0; i<(choosing ? SpeciesCount : Columns); ++i)
				{
					const auto rect = Cell(i,choosing);
					if (::PtInRect(&rect,mouse)) _hot = i;
				}
		}
	}
	if (down(KeyType::LeftMouse)) _pressed = _hot;
	const bool release = input->GetButtonUp(KeyType::LeftMouse);
	const int click = release && _pressed == _hot ? _hot : -1;
	if (release) _pressed = -1;
	if (click == Exit) { Close(); return; }
	if (!manage) return;
	if (click == Cancel) { Show(Page::Tank); return; }

	const bool confirm = down(KeyType::SpaceBar) || down(KeyType::Enter);
	if (_page == Page::Take)
	{
		if (confirm || click == Action)
			if (const auto* fish = At(_slot)) Send(Protocol::AQUARIUM_TAKE,fish->item());
		return;
	}
	if (!choosing && (down(KeyType::F) || click == Action))
	{
		if (!_tank.fish().empty() && !FedToday() && InBag(Protocol::ITEM_TYPE_FISH_FOOD)) Send(Protocol::AQUARIUM_FEED);
		return;
	}

	const int dx = int(down(KeyType::Right) || down(KeyType::D)) - int(down(KeyType::Left) || down(KeyType::A));
	const int dy = int(down(KeyType::Down) || down(KeyType::S)) - int(down(KeyType::Up) || down(KeyType::W));
	const int count = choosing ? SpeciesCount : Columns;
	auto& selected = choosing ? _species : _slot;
	if (dx || dy)
	{
		_notice = nullptr;
		selected = (selected + count + dx + dy*(choosing ? Columns : 1)) % count;
	}
	if (click >= 0 && click < count) selected = click;
	else if (!confirm) return;

	if (choosing)
	{
		if (InBag(Fishing::Species[_species])) Send(Protocol::AQUARIUM_ADD,Fishing::Species[_species]);
		return;
	}
	if (At(_slot)) { Show(Page::Take); return; }

	Show(Page::Choose);
	_species = 0;
	for (int i=0; i<SpeciesCount; ++i)
		if (InBag(Fishing::Species[i])) { _species = i; break; }
}

void AquariumUI::Render(HDC dc) const
{
	if (!_open) return;
	const auto* food = InBag(Protocol::ITEM_TYPE_FISH_FOOD);
	const auto saved = ::SaveDC(dc);
	if (!saved) return;
	if (_shade && _pixel)
		::AlphaBlend(dc,0,0,GWinSizeX,GWinSizeY,_shade,0,0,1,1,{ AC_SRC_OVER,0,117,0 });
	::OffsetViewportOrgEx(dc,Left,Top,nullptr);
	::SetTextAlign(dc,TA_LEFT | TA_TOP | TA_NOUPDATECP);
	::SetBkMode(dc,TRANSPARENT);
	UI::DrawSprite(dc,L"Shop",0,0);
	const bool guest = _ready && _readOnly;
	const bool choosing = _page == Page::Choose;
	const bool taking = _page == Page::Take;
	Label(dc,165,305,28,guest ? L"친구의 어항" : L"옥탑방 어항",_title,Ink);
	Label(dc,330,421,28,std::format(L"{} / {}마리",_tank.fish_size(),Columns),_detail,Jade);
	UI::DrawSprite(dc,_pressed == Exit && _hot == Exit ? L"UI_X_Press" : L"Ui_X",CloseRect.left,CloseRect.top);
	if (_hot == Exit) Utils::DrawRectBorder(dc,{446.f,28.f},26,26,Umber);
	AquariumArt::DrawPreview(dc,30,62,_tank,_fedAt);

	for (int i=0; i<(choosing ? SpeciesCount : Columns); ++i)
	{
		const auto rect = Cell(i,choosing);
		const int x = rect.left, y = (rect.top+rect.bottom)/2;
		const bool selected = !guest && i == (choosing ? _species : _slot);
		const auto ink = selected ? Cream : Ink;
		const auto accent = selected ? Gold : Umber;
		Frame(dc,rect,selected,_hot == i);
		if (choosing)
		{
			const auto type = Fishing::Species[i];
			const auto* stack = InBag(type);
			const auto count = stack ? stack->count() : 0;
			UI::DrawItemIcon(dc,type,x+6,y-14);
			Label(dc,x+42,x+134,y-9,Fishing::Name(type),_detail,count || selected ? ink : Faded);
			Label(dc,x+36,x+134,y+10,count ? std::format(L"{}{}",count,count > 999999 ? L"" : L"마리") : L"없음",_detail,accent);
		}
		else if (const auto* fish = At(i))
		{
			UI::DrawItemIcon(dc,fish->item(),x+8,y-14);
			Label(dc,x+44,x+130,y-9,Fishing::Name(fish->item()),_body,ink);
			Label(dc,x+44,x+82,y+11,L"성장",_detail,accent);
			Growth(dc,x+86,y+6,fish->growth());
		}
		else
		{
			if (!guest)
			{
				Fill(dc,x+15,y-1,12,3,accent);
				Fill(dc,x+20,y-6,3,13,accent);
			}
			Label(dc,x+(guest ? 0 : 28),x+136,y,guest ? L"빈자리" : L"물고기 넣기",_detail,ink);
		}
	}

	const auto* notice = _pending ? L"저장하고 있어요…" :
		::GetTickCount64() < _noticeUntil ? _notice : nullptr;
	if (!choosing)
	{
		const auto* fish = At(_slot);
		const bool fed = FedToday();
		if (!_ready || guest)
		{
			Label(dc,30,450,264,notice ? notice : guest ? L"친구가 키우는 물고기예요." : L"어항을 불러오고 있어요…",_body,Jade);
			if (guest) Label(dc,30,450,289,L"어항의 주인만 물고기를 돌볼 수 있어요.",_detail,Umber);
		}
		else
		{
			const bool grown = fish && fish->growth() == Aquarium::MaxGrowth;
			const auto tip = taking ? (grown ? L"꺼내도 다 자란 상태가 유지돼요." :
				fish && fish->growth() ? L"꺼내면 성장 중인 하트가 사라져요." : L"다 키우면 두 배 값에 팔 수 있어요.") :
				fed ? L"내일 다시 먹이를 줄 수 있어요." :
				!food ? L"물고기 밥은 낚시용품점에서 팔아요." :
				grown ? L"다 자랐어요. 두 배 값에 팔 수 있어요." : L"세 번 먹으면 다 자라요.";
			const auto action = taking ? L"가방으로 꺼낼까요?" :
				fish ? L"선택한 물고기 꺼내기" : L"가방에서 물고기를 골라요.";
			const auto caption = grown && taking && !notice ?
				std::format(L"꺼낼까요?  판매가 {}원",Fishing::SalePrice(fish->item(),true)) :
				wstring(notice ? notice : action);
			Label(dc,30,302,259,caption,_body,taking ? Rust : Jade,DT_LEFT);
			Label(dc,30,302,282,tip,_detail,Umber,DT_LEFT);
			const bool disabled = _pending || (!taking && (fed || !food || _tank.fish().empty()));
			const bool pressed = _pressed == Action && _hot == Action;
			UI::DrawSprite(dc,disabled ? L"ShopBuyDisabled" : pressed ? L"ShopBuyPressed" : L"ShopBuy",
				ActionRect.left,ActionRect.top);
			Label(dc,306,382,269,taking ? L"꺼내기" : fed ? L"먹이 완료" : L"먹이 주기",_detail,Cream);
			Label(dc,382,438,269,taking ? L"Space" : L"F",_detail,Ink);
		}
	}
	if (choosing || taking)
	{
		if (choosing)
		{
			const auto* stack = InBag(Fishing::Species[_species]);
			const auto prompt = !stack ? L"가방에 이 물고기가 없어요." :
				stack->mature_count() == stack->count() ? L"다 자란 물고기를 넣어요." :
				stack->mature_count() ? L"덜 자란 물고기부터 넣어요." :
				std::format(L"{}번 자리에 넣을 물고기를 골라요.",_slot+1);
			Label(dc,30,326,310,notice ? notice : prompt,_detail,Jade,DT_LEFT);
		}
		Label(dc,30,328,337,choosing ? L"방향키  선택     Space  넣기" : L"Space  가방으로 꺼내기",_detail,Umber,DT_LEFT);
		Fill(dc,338,303,112,37,Umber);
		Fill(dc,339,304,110,35,_hot == Cancel ? Gold : Cream);
		Label(dc,338,450,321,L"Esc  취소",_detail,Ink);
	}
	else
	{
		if (guest || !_ready)
			Label(dc,30,450,314,L"Esc  닫기",_detail,Umber);
		else
		{
			UI::DrawItemIcon(dc,Protocol::ITEM_TYPE_FISH_FOOD,30,301);
			Label(dc,66,184,315,std::format(L"물고기 밥 {}개",food ? food->count() : 0),_detail,food ? Jade : Rust,DT_LEFT);
			Label(dc,184,451,315,L"←→ 선택    Space 결정    Esc 닫기",_detail,Umber,DT_RIGHT);
		}
	}
	::RestoreDC(dc,saved);
}
