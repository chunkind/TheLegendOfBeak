#include "pch.h"
#include "GameMenuUI.h"
#include "PlayerPage.h"
#include "PlayerArt.h"
#include "NetMgr.h"
#include "ClientPacketHandler.h"
#include "MyPlayer.h"
#include "ResMgr.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include <algorithm>
#include <format>

using namespace PaperUI;

namespace
{
	constexpr BLENDFUNCTION Alpha{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };

	void SpriteAt(HDC dc, const wchar_t* name, int x, int y, int width = 0)
	{
		auto* sprite = GET(ResMgr)->GetSprite(name);
		if (!sprite) return;
		const auto src = sprite->GetPos(), size = sprite->GetSize();
		const int w = width ? width : size.x;
		::AlphaBlend(dc, x, y, w, size.y, sprite->GetDC(), src.x, src.y, w, size.y, Alpha);
	}

	void Portrait(HDC dc, const Player& player)
	{
		// Retain the character's original pixel scale and use the front idle animation.
		Fill(dc, 30, 72, 126, 150, Ink);
		Fill(dc, 31, 73, 124, 148, RGB(189, 124, 67));
		Fill(dc, 32, 74, 122, 146, Gold);
		Fill(dc, 34, 76, 118, 142, Ink);
		Fill(dc, 35, 77, 116, 97, RGB(158, 211, 206));
		constexpr auto cloud = RGB(255, 247, 215);
		for (POINT p : { POINT{ 42, 98 }, POINT{ 117, 90 } })
		{
			Fill(dc, p.x, p.y, 26, 3, cloud);
			Fill(dc, p.x+5, p.y-3, 16, 3, cloud);
			Fill(dc, p.x+8, p.y-5, 9, 2, cloud);
		}
		for (int x=0; x<116; x+=2)
		{
			const int ridge = 113 + (std::min)(abs(x-24), abs(x-110)) / 2;
			const int hill = 130 + (std::min)(x, 116-x) / 4;
			Fill(dc, 35+x, ridge, 2, 145-ridge, RGB(103, 164, 141));
			Fill(dc, 35+x, hill, 2, 145-hill, RGB(74, 133, 97));
		}
		Fill(dc, 35, 145, 116, 29, RGB(179, 202, 112));
		Fill(dc, 35, 145, 116, 2, RGB(220, 226, 137));
		for (POINT p : { POINT{ 46, 153 }, POINT{ 62, 166 }, POINT{ 121, 154 }, POINT{ 136, 163 } })
		{
			Fill(dc, p.x, p.y, 5, 2, RGB(107, 156, 82));
			Fill(dc, p.x+2, p.y-2, 1, 3, RGB(107, 156, 82));
			Fill(dc, p.x+1, p.y-3, 3, 2, cloud);
		}
		Fill(dc, 75, 159, 36, 4, RGB(114, 148, 77));
		Fill(dc, 81, 158, 24, 6, RGB(114, 148, 77));
		player.RenderPortrait(dc, 93, 162);
		Fill(dc, 35, 175, 116, 42, Jade);
		Fill(dc, 35, 175, 116, 1, RGB(76, 130, 110));
	}

	const wchar_t* AttackStyle(WeaponType weapon)
	{
		switch (weapon)
		{
		case WeaponType::OBJECT_WEAPON_TYPE_BOW: return L"활";
		case WeaponType::OBJECT_WEAPON_TYPE_STAFF: return L"지팡이";
		default: return L"주먹"; // The default weapon plays the punch animation.
		}
	}

	std::wstring Won(int32 money)
	{
		auto text = std::to_wstring(money);
		for (int i = int(text.size()) - 3; i > 0; i -= 3)
			text.insert(i, L",");
		return text + L"원";
	}
}

RECT GameMenuUI::CharacterCloseButton()
{
	return { Left + 430, Top + 12, Left + 462, Top + 44 };
}

void GameMenuUI::RenderPlayerPage(HDC dc) const
{
	// Re-read the live player every frame. The world keeps ticking with this page open.
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return;
	const auto& info = player->info;
	const auto& stat = player->GetStat();
	::OffsetViewportOrgEx(dc, Left, Top, nullptr);
	::SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
	SpriteAt(dc, L"Shop", 0, 0);
	Label(dc, 165, 305, 28, IsSkillOpen() ? L"스킬 연습장" : IsEquipmentOpen() ? L"장비와 의상" : L"캐릭터 정보", _titleFont, Ink);
	const auto close = CharacterCloseButton();
	const int closeIndex = IsEquipmentOpen() ? GearClose : 0;
	SpriteAt(dc, _pressed == closeIndex && _hot == closeIndex ? L"UI_X_Press" : L"Ui_X",
		close.left-Left, close.top-Top);
	if (_hot == closeIndex) Utils::DrawRectBorder(dc, { 446.f, 28.f }, 26, 26, Umber);
	if (IsSkillOpen())
	{
		RenderSkills(dc);
		return;
	}
	if (IsEquipmentOpen())
	{
		RenderEquipment(dc);
		return;
	}

	Portrait(dc, *player);
	const auto name = info.name().empty() || info.name().starts_with("Player ")
		? PlayerArt::Name(info.character()) : CoreUtil::TrnWstr(info.name());
	Label(dc, 39, 93, 195, name, _bodyFont, RGB(255, 242, 202));
	Label(dc, 93, 149, 195, std::format(L"Lv.{}", player->GetLevel()), _detailFont, Gold);

	auto meter = [&](int y, const wchar_t* title, int current, int maximum,
		COLORREF light, COLORREF base, COLORREF shade)
	{
		Label(dc, 205, 291, y, title, _detailFont, Ink, DT_LEFT);
		Label(dc, 291, 448, y, std::format(L"{} / {}", current, maximum), _bodyFont, Ink, DT_RIGHT);
		Fill(dc, 180, y+15, 268, 14, Ink);
		Fill(dc, 181, y+16, 266, 12, RGB(198, 151, 100));
		Fill(dc, 181, y+18, 266, 10, RGB(240, 209, 160));
		if (current <= 0 || maximum <= 0) return;
		const int width = std::clamp(int(266LL * current / maximum), 1, 266);
		Fill(dc, 181, y+16, width, 12, base);
		Fill(dc, 181, y+16, width, 2, light);
		Fill(dc, 181, y+26, width, 2, shade);
	};

	constexpr int goal = PlayerStats::ExperiencePerLevel;
	const int progress = player->GetLevelExperience();
	SpriteAt(dc, L"HpBar", 178, 67, 20);
	SpriteAt(dc, L"MpBar", 178, 120, 20);
	SpriteAt(dc, L"MonsterBossLeft", 183, 185);
	meter(83, L"체력", info.hp(), info.maxhp(), RGB(255,152,117), RGB(233,75,69), RGB(159,29,48));
	meter(136, L"마나", stat.mp, stat.maxMp, RGB(113,206,249), RGB(67,139,232), RGB(33,68,162));
	meter(189, L"경험치", progress, goal, RGB(205,230,143), RGB(122,182,101), RGB(62,122,82));

	auto detail = [&](int x, const wchar_t* title, const std::wstring& value)
	{
		Label(dc, x-54, x+54, 259, title, _detailFont, Umber);
		Label(dc, x-54, x+54, 282, value, _bodyFont, Ink);
	};
	for (int x : { 132, 240, 348 })
		Fill(dc, x, 255, 1, 33, RGB(207, 161, 105));
	detail(78, L"공격력", std::to_wstring(info.attack()));
	detail(186, L"방어력", std::to_wstring(info.defence()));
	detail(294, L"공격 방식", info.weapon() == Protocol::GEAR_GLOVES ? L"권투 장갑" : AttackStyle(player->GetWeaponType()));
	detail(402, L"이동 속도", std::format(L"{:.2f}칸/초", stat.speed / GPixcelWidth));

	SpriteAt(dc, L"ShopCoin", 32, 303);
	Label(dc, 64, 233, 315, Won(info.money()), _bodyFont, Ink, DT_LEFT);
	Label(dc, 238, 448, 315, std::format(L"다음 레벨까지  {} EXP", goal - progress), _detailFont, Jade, DT_RIGHT);
}

namespace
{
	struct Column
	{
		int first, count, x, width, pitch;
		const wchar_t* label;
	};
	constexpr Column Columns[]{
		{ 0, 2, 24, 92, 78, L"무기" },
		{ 2, 5, 122, 173, 31, L"상의" },
		{ 7, 3, 301, 155, 52, L"하의" },
	};

	constexpr int ColumnFor(int index)
	{
		return index < Columns[1].first ? 0 : index < Columns[2].first ? 1 : 2;
	}

	Protocol::GearItem Equipped(const Protocol::ObjectInfo& info, Protocol::GearItem item)
	{
		if (Equipment::IsWeapon(item)) return info.weapon();
		return Equipment::IsTop(item) ? info.top() : info.bottom();
	}
}

int GameMenuUI::MoveGearSelection(int index, int dx, int dy)
{
	const int col = ColumnFor(index);
	const auto& current = Columns[col];
	const int row = index - current.first;
	if (!dx)
		return current.first + (row + dy + current.count) % current.count;

	// Keep the cursor at the nearest height across columns of different lengths.
	constexpr int count = int(std::size(Columns));
	const auto& next = Columns[(col + dx + count) % count];
	return next.first + (2 * row + 1) * next.count / (2 * current.count);
}

RECT GameMenuUI::GearButton(int index)
{
	if (index == GearClose) return CharacterCloseButton();
	if (index == GearAction) return { Left+294, Top+281, Left+438, Top+325 };
	const auto& col = Columns[ColumnFor(index)];
	const int x = Left + col.x;
	const int y = Top + 78 + (index - col.first) * col.pitch;
	return { x, y, x + col.width, y + col.pitch - (col.count == 5 ? 1 : 4) };
}

void GameMenuUI::ToggleEquipment(int index)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.resting() || index < 0 || index >= GearClose)
		return;

	const auto item = PlayerArt::For(player->info.character()).gear[index].item;
	const auto desired = Equipped(player->info, item) == item ? Protocol::GEAR_NONE : item;
	Protocol::C_Equip request;
	if (Equipment::IsWeapon(item)) request.set_weapon(desired);
	else if (Equipment::IsTop(item)) request.set_top(desired);
	else request.set_bottom(desired);
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_Equip));
}

void GameMenuUI::RenderEquipment(HDC dc) const
{
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	const auto& info = player->info;
	constexpr COLORREF cream = RGB(255, 244, 205);
	constexpr COLORREF green = RGB(44, 106, 65);
	constexpr COLORREF red = RGB(159, 47, 31);
	static_assert(GearClose == std::size(PlayerArt::Woodi.gear));
	const auto& cards = PlayerArt::For(info.character()).gear;
	for (const auto& col : Columns)
		Label(dc, col.x, col.x + col.width, 67, col.label, _detailFont, Umber);

	for (int i = 0; i < GearClose; ++i)
	{
		const auto& card = cards[i];
		const bool wearing = Equipped(info, card.item) == card.item;
		const bool selected = _selected == i;
		const auto rect = GearButton(i);
		const int x = rect.left - Left;
		const int y = rect.top - Top + (_pressed == i && _hot == i ? 1 : 0);
		const int w = rect.right - rect.left, h = rect.bottom - rect.top;
		const auto text = selected ? cream : Ink;
		const auto accent = selected ? Gold : wearing ? Jade : Umber;
		Fill(dc, x, y, w, h, selected ? Ink : wearing ? Jade : RGB(160, 107, 66));
		Fill(dc, x+1, y+1, w-2, h-2, selected ? Gold : cream);
		Fill(dc, x+2, y+2, w-4, h-4, selected ? Jade : wearing ? RGB(219, 230, 183) : RGB(249, 224, 179));

		const int bonus = Equipment::Bonus(card.item);
		if (Equipment::IsWeapon(card.item))
		{
			SpriteAt(dc, card.icon, x+w/2-16, y+3);
			Label(dc, x+3, x+w-3, y+43, card.name, _detailFont, text);
			Label(dc, x+3, x+w-3, y+61, std::format(L"공격력 +{}", bonus), _detailFont, accent);
		}
		else if (Equipment::IsTop(card.item))
		{
			SpriteAt(dc, card.icon, x+3, y+h/2-16);
			Label(dc, x+38, x+w-29, y+h/2, card.name, _detailFont, text, DT_LEFT);
			Label(dc, x+w-30, x+w-6, y+h/2, std::format(L"+{}", bonus), _detailFont, accent, DT_RIGHT);
		}
		else
		{
			SpriteAt(dc, card.icon, x+5, y+h/2-16);
			Label(dc, x+38, x+w-3, y+14, card.name, _detailFont, text, DT_LEFT);
			Label(dc, x+38, x+w-3, y+33, std::format(L"방어력 +{}", bonus), _detailFont, accent, DT_LEFT);
		}
		if (wearing)
		{
			const int u = x+2, v = y+2;
			Fill(dc, u, v, 13, 13, selected ? Gold : Jade);
			for (int k = 0; k < 4; ++k)
				Fill(dc, u+2+k, v+6+k, 2, 2, selected ? Ink : cream);
			for (int k = 0; k < 6; ++k)
				Fill(dc, u+5+k, v+9-k, 2, 2, selected ? Ink : cream);
		}
	}

	// Show the actual totals and only preview the slot that will change.
	const auto item = cards[_selected].item;
	const auto current = Equipped(info, item);
	const bool remove = item == current;
	const int delta = (remove ? 0 : Equipment::Bonus(item)) - Equipment::Bonus(current);
	auto comparison = [&](int y, const wchar_t* title, int total, int change)
	{
		Label(dc, 27, 86, y, title, _detailFont, Umber, DT_LEFT);
		Label(dc, 83, 133, y, std::to_wstring(total), _bodyFont, Ink, DT_RIGHT);
		if (change && !info.resting())
		{
			Label(dc, 138, 158, y, L"→", _detailFont, Umber);
			Label(dc, 162, 214, y, std::to_wstring(total + change), _bodyFont, change > 0 ? green : red, DT_LEFT);
		}
	};
	comparison(269, L"공격력", info.attack(), Equipment::IsWeapon(item) ? delta : 0);
	comparison(305, L"방어력", info.defence(), !Equipment::IsWeapon(item) ? delta : 0);
	// Show the server-confirmed outfit beside the numerical comparison.
	Fill(dc, 231, 314, 38, 4, RGB(224, 183, 132));
	Fill(dc, 237, 313, 26, 6, RGB(224, 183, 132));
	player->RenderPortrait(dc, 250, 317);
	const auto rect = GearButton(GearAction);
	const int x = rect.left - Left, y = rect.top - Top;
	const bool pressed = _pressed == GearAction && _hot == GearAction;
	const bool outfit = !Equipment::IsWeapon(item);
	const wchar_t* action = outfit ? (remove ? L"벗기" : L"입기") :
		remove ? L"해제" : current == Protocol::GEAR_NONE ? L"장착" : L"교체";
	const auto caption = std::format(L"{} · {}", Columns[ColumnFor(_selected)].label, cards[_selected].name);
	Label(dc, x-10, x+154, y-18, info.resting() ? L"침대에서 일어나세요" : caption,
		_detailFont, Ink);
	SpriteAt(dc, info.resting() ? L"ShopBuyDisabled" : pressed ? L"ShopBuyPressed" : L"ShopBuy", x, y);
	Label(dc, x, x+76, y+21, action, _bodyFont, cream);
	Label(dc, x+76, x+132, y+21, L"Space", _detailFont, Ink);
}
