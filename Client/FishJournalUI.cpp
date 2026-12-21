#include "pch.h"
#include "GameMenuUI.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "PlayerArt.h"
#include "PlayerPage.h"
#include "ResMgr.h"
#include "SceneMgr.h"
#include "Texture.h"
#include "UI.h"
#include "../Common/Fishing.h"
#include <algorithm>
#include <format>

using namespace PaperUI;

namespace
{
	constexpr int SpeciesCount = int(std::size(Fishing::Species));
	constexpr int PageWidth = 320, Height = 436;
	constexpr int OriginX = GWinSizeX / 2 - PageWidth, OriginY = (GWinSizeY - Height) / 2;
	constexpr RECT CloseRect{ 588, 13, 620, 45 };
	constexpr COLORREF Cream = RGB(255, 240, 191), Rust = RGB(164, 56, 39);
	constexpr COLORREF Rule = RGB(209, 159, 103), Faded = RGB(121, 96, 76);
	constexpr BLENDFUNCTION Alpha{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	constexpr RECT Row(int i)
	{
		constexpr int step = 246 / SpeciesCount;
		const int top = 116 + step * i;
		return { 28, top, 294, top + step - 5 };
	}

	struct Note { const wchar_t* first; const wchar_t* second; };
	constexpr Note Notes[]{
		{ L"사계절 내내 만날 수 있어.", L"떡밥이나 지렁이를 걸어 봐." },
		{ L"사계절 내내 낚을 수 있어.", L"떡밥과 민물새우를 좋아해." },
		{ L"비가 올 때 지렁이를 걸어 봐.", L"강이 어는 겨울에는 볼 수 없어." },
		{ L"겨울에만 찾아오는 물고기야.", L"얼음낚시엔 지렁이가 잘 통해." },
		{ L"민물새우를 쓰면 10% 확률로 잡혀.", L"친구와 네 칸 안에서 낚으면 30%야." },
		{ L"폭우가 쏟아질 때 찌를 던져 봐.", L"비가 잦아들기 전에 낚아채!" }
	};
	static_assert(std::size(Notes) == SpeciesCount);

	void DrawBook(HDC dc)
	{
		// Use the original blossom, seal and paper grain at their native resolution.
		// Only repeat strips of unprinted paper between the top and bottom edges.
		auto* paper = GET(ResMgr)->GetTexture(L"Shop");
		if (!paper) return;
		Fill(dc, PageWidth-8, 5, 20, Height-12, Ink);
		Fill(dc, PageWidth, 6, 4, Height-14, Umber);
		for (int base : { 0, PageWidth })
		{
			auto strip = [&](int x, int src, int width, int y, int sy, int height)
			{
				::AlphaBlend(dc,base+x,y,width,height,paper->GetDC(),src,sy,width,height,Alpha);
			};
			if (!base)
			{
				strip(0,0,202,0,0,60);
				strip(202,234,104,0,0,60);
			}
			else
			{
				strip(0,0,14,0,0,60);
				strip(14,168,138,0,0,60);
				strip(152,168,138,0,0,60);
				strip(290,430,16,0,0,60);
			}
			strip(306,466,14,0,0,60);
			for (int y = 60; y < Height-24; y += 132)
			{
				const int h = (std::min)(132, Height-24-y);
				strip(0,0,204,y,71,h);
				strip(204,364,116,y,71,h);
			}
			strip(0,0,204,Height-24,336,24);
			strip(204,364,116,Height-24,336,24);
			// Omit the loose ties along the inner edge under the binding.
			if (base)
				for (int y=36; y<Height-24; y+=80)
					strip(0,0,18,y,73,(std::min)(80,Height-24-y));
		}
		for (int y : { 48, 154, 274, 380 })
		{
			Fill(dc,305,y-4,30,9,Ink);
			Fill(dc,306,y-3,28,7,Umber);
			Fill(dc,307,y-2,26,4,Rule);
			Fill(dc,308,y-2,22,1,Cream);
			for (int x : { 308,329 }) Fill(dc,x,y-3,2,6,Umber);
		}
	}

	void DrawFish(HDC dc, int index, bool known)
	{
		// A small river diorama behind the printed specimen. Keep the central
		// 160 x 96 area clear so the outline also reads before discovery.
		constexpr int x = 344, y = 69, width = 270, height = 126;
		Fill(dc,x-2,y-2,width+4,height+4,Umber);
		Fill(dc,x-1,y-1,width+2,height+2,Gold);
		constexpr COLORREF depths[]{ RGB(134,196,198), RGB(78,172,170), RGB(54,142,150), RGB(49,116,124) };
		for (int i=0; i<4; ++i)
			Fill(dc,x,y+i*30,width,height-i*30,depths[i]);
		for (int i=0; i<4; ++i)
		{
			for (int px=0; px<width-19; px+=19)
			{
				const int py = y + 30*i;
				const int rise = (px*7 + i*5) % 8;
				Fill(dc,x+px,py,19,rise+1,i ? depths[i-1] : RGB(208,220,202));
				if ((px+i)%3 == 0)
					Fill(dc,x+px+6,py+rise+4,9,1,i ? depths[i-1] : Cream);
			}
		}
		for (int side : { -1, 1 })
		{
			const int edge = side == 1 ? x : x+width-1;
			for (int i=0; i<5; ++i)
			{
				const int bx = edge + side*(7+i*7);
				const int h = 25 + (i*23+side*7+16)%38;
				for (int j=0; j<h; j+=4)
				{
					const int stem = bx + (j/8%2 ? 1 : -1);
					Fill(dc,stem,y+height-4-j,3,4,Jade);
					Fill(dc,stem+1,y+height-4-j,1,4,RGB(121,167,63));
					Fill(dc,stem+(j%8 ? -3 : 3),y+height-5-j,3,2,RGB(146,181,78));
				}
			}
			for (int i=0; i<7; ++i)
			{
				const int px = edge + side*(6+i*10);
				const int h = 4 + (i*13+6)%10;
				Fill(dc,px-6,y+height-h,13,h,RGB(44,53,75));
				Fill(dc,px-4,y+height-h-2,9,4,RGB(80,129,132));
				Fill(dc,px-3,y+height-h-2,5,1,RGB(146,179,163));
			}
			for (int i=0; i<4; ++i)
			{
				const int px = edge + side*(32+(i*7+side*3)%20);
				const int py = y + 26 + i*12 + side*5;
				Fill(dc,px-1,py-2,3,1,Cream);
				Fill(dc,px-1,py+2,3,1,depths[0]);
				for (int d : { -2,2 }) Fill(dc,px+d,py-1,1,3,depths[0]);
			}
		}

		if (auto* fish = GET(ResMgr)->GetTexture(L"FishJournal"))
			::AlphaBlend(dc,x+55,y+15,160,96,fish->GetDC(),known ? 0 : 160,index*96,160,96,Alpha);
	}
}

int GameMenuUI::JournalStart()
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	const auto last = player->FishingLine().LastCatch();
	for (int i=0; i<SpeciesCount; ++i)
		if (Fishing::Species[i] == last) return i;
	for (int i=0; i<SpeciesCount; ++i)
		if (player->FindFish(Fishing::Species[i])) return i;
	return 0;
}

void GameMenuUI::UpdateJournal()
{
	auto* input = GET(InputMgr);
	const auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const POINT mouse{ _mouse.x - OriginX, _mouse.y - OriginY };
	_hot = ::PtInRect(&CloseRect,mouse) ? SpeciesCount : -1;
	for (int i=0; i<SpeciesCount; ++i)
	{
		const auto rect = Row(i);
		if (::PtInRect(&rect,mouse)) _hot = i;
	}
	if (down(KeyType::LeftMouse)) _pressed = _hot;
	if (input->GetButtonUp(KeyType::LeftMouse))
	{
		if (_hot >= 0 && _pressed == _hot)
		{
			if (_hot == SpeciesCount) Back();
			else _selected = _hot;
		}
		_pressed = -1;
		return;
	}

	const bool prev = down(KeyType::W) || down(KeyType::Up) || down(KeyType::Left) || down(KeyType::A);
	const bool next = down(KeyType::S) || down(KeyType::Down) || down(KeyType::Right) || down(KeyType::D);
	if (prev || next)
		_selected = (_selected + SpeciesCount + (prev ? -1 : 1)) % SpeciesCount;
}

void GameMenuUI::RenderJournal(HDC dc) const
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return;
	::OffsetViewportOrgEx(dc,OriginX,OriginY,nullptr);
	::SetTextAlign(dc,TA_LEFT | TA_TOP | TA_NOUPDATECP);
	DrawBook(dc);
	UI::DrawSprite(dc,_pressed == SpeciesCount && _hot == SpeciesCount ? L"UI_X_Press" : L"Ui_X",
		CloseRect.left,CloseRect.top);
	if (_hot == SpeciesCount) Utils::DrawRectBorder(dc,{604.f,29.f},26,26,Umber);

	Label(dc,160,274,28,L"낚시 도감",_titleFont,Ink);
	int discovered = 0;
	uint64 total = 0;
	for (int i=0; i<SpeciesCount; ++i)
	{
		const auto type = Fishing::Species[i];
		const auto* entry = player->FindFish(type);
		const auto r = Row(i);
		const int cy = (r.top + r.bottom) / 2;
		const bool selected = _selected == i;
		if (selected || _hot == i)
		{
			const int h = r.bottom - r.top;
			Fill(dc,r.left,r.top,266,h,selected ? Ink : Rule);
			Fill(dc,r.left+1,r.top+1,264,h-2,selected ? Gold : Cream);
			Fill(dc,r.left+2,r.top+2,262,h-4,selected ? Jade : RGB(249,223,172));
		}
		else
			Fill(dc,r.left+2,r.bottom-1,262,1,Rule);
		const auto ink = selected ? Cream : Ink;
		const auto accent = selected ? Gold : Jade;
		Label(dc,34,63,cy,std::format(L"{:02}",i+1),_detailFont,selected ? Gold : Umber);
		if (entry)
		{
			++discovered;
			total += entry->count();
			UI::DrawItemIcon(dc,type,66,cy-14);
			Label(dc,109,186,cy,Fishing::Name(type),_bodyFont,ink,DT_LEFT);
			Label(dc,187,284,cy,std::format(L"{}마리",entry->count()),_detailFont,accent,DT_RIGHT);
		}
		else
		{
			Label(dc,65,99,cy,L"?",_titleFont,accent);
			Label(dc,109,180,cy,L"미발견",_detailFont,selected ? Cream : Faded,DT_LEFT);
			Label(dc,192,282,cy,L"—",_detailFont,selected ? Cream : Faded,DT_RIGHT);
		}
	}

	Label(dc,30,191,77,std::format(L"{}의 기록",PlayerArt::Name(player->info.character())),_bodyFont,Ink,DT_LEFT);
	const bool complete = discovered == SpeciesCount;
	Label(dc,156,292,77,std::format(L"{}{} / {}종",complete ? L"완성  " : L"",discovered,SpeciesCount),
		_detailFont,complete ? Rust : Jade,DT_RIGHT);
	for (int i=0; i<SpeciesCount; ++i)
	{
		constexpr int step = 264 / SpeciesCount;
		const int x = 30 + step * i;
		Fill(dc,x,96,step-2,7,Umber);
		Fill(dc,x+1,97,step-4,5,i<discovered ? Jade : RGB(238,199,144));
		if (i<discovered) Fill(dc,x+1,97,step-4,1,RGB(78,172,170));
	}

	Label(dc,31,126,379,L"총 어획량",_detailFont,Umber,DT_LEFT);
	Label(dc,116,291,379,std::format(L"{}마리",total),_bodyFont,Jade,DT_RIGHT);
	Fill(dc,29,395,264,1,Rule);
	Label(dc,20,301,411,L"↑↓  어종 선택     B  도감 닫기",_detailFont,Umber);

	const auto species = Fishing::Species[_selected];
	const auto* record = player->FindFish(species);
	uint32 held = 0;
	for (const auto& stack : player->GetInventory())
		if (stack.item_type() == species) held = stack.count();

	Fill(dc,343,17,50,25,Jade);
	Label(dc,343,393,29,std::format(L"{:02}",_selected+1),_bodyFont,Cream);
	Label(dc,404,567,29,record ? Fishing::Name(species) : L"미발견",_titleFont,Ink,DT_LEFT);
	DrawFish(dc,_selected,record != nullptr);

	auto field = [&](int y, const wchar_t* caption, const wstring& value, COLORREF color)
	{
		Label(dc,345,439,y,caption,_detailFont,Umber,DT_LEFT);
		Label(dc,440,613,y,value,_bodyFont,color,DT_RIGHT);
		Fill(dc,345,y+16,268,1,Rule);
	};
	const auto best = record && record->best_cm() ? std::format(L"{} cm",record->best_cm()) :
		record ? L"미측정" : L"—";
	field(217,L"최대 길이",best,record ? Rust : Faded);
	field(250,L"길이 범위",std::format(L"{} ~ {} cm",Fishing::MinCm(species),Fishing::MaxCm(species)),Ink);
	field(283,L"가방 수량",std::format(L"{}마리",held),Ink);
	field(316,L"일반 / 성장",std::format(L"{}원 / {}원",Fishing::Price(species),Fishing::SalePrice(species,true)),Ink);

	const auto& note = Notes[_selected];
	Label(dc,345,612,355,L"낚시 메모",_detailFont,Jade,DT_LEFT);
	if (species == Protocol::ITEM_TYPE_STORM_EEL)
		Label(dc,423,612,355,std::format(L"희귀 · 폭우 한정 {}%",Fishing::StormEelPercent),_detailFont,Rust,DT_RIGHT);
	else if (record && record->imported())
		Label(dc,423,612,355,std::format(L"기존 {}마리 포함",record->imported()),_detailFont,Faded,DT_RIGHT);
	Label(dc,345,616,381,note.first,_detailFont,Ink,DT_LEFT);
	Label(dc,345,616,404,note.second,_detailFont,Ink,DT_LEFT);
}
