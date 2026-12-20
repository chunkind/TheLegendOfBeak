#include "pch.h"
#include "GameMenuUI.h"
#include "PlayerPage.h"
#include "../Common/Equipment.h"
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
	Label(dc, 165, 305, 28, IsSkillOpen() ? L"스킬 연습장" : IsEquipmentOpen() ? L"장비" : L"캐릭터 정보", _titleFont, Ink);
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
		? L"하리" : CoreUtil::TrnWstr(info.name());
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
	constexpr const wchar_t* GearNames[]{ L"권투 장갑", L"나무 활", L"청조끼", L"포수 보호대" };
	constexpr const wchar_t* GearSprites[]{ L"GearGloves", L"GearBow", L"GearDenim", L"GearCatcher" };
	static_assert(std::size(GearNames) == std::size(Equipment::Items));
	static_assert(std::size(GearSprites) == std::size(Equipment::Items));

	Protocol::GearItem Equipped(const Protocol::ObjectInfo& info, Protocol::GearItem item)
	{
		return Equipment::IsWeapon(item) ? info.weapon() : info.armor();
	}
}

RECT GameMenuUI::GearButton(int index)
{
	if (index == GearClose) return CharacterCloseButton();
	if (index == GearAction) return { Left+294, Top+281, Left+438, Top+325 };
	const int x = Left + 26 + (index / 2) * 220;
	const int y = Top + 84 + (index % 2) * 74;
	return { x, y, x+208, y+64 };
}

void GameMenuUI::ToggleEquipment(int index)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.resting() || index < 0 || index >= GearClose)
		return;

	const auto item = Equipment::Items[index];
	const auto desired = Equipped(player->info, item) == item ? Protocol::GEAR_NONE : item;
	Protocol::C_Equip request;
	if (Equipment::IsWeapon(item)) request.set_weapon(desired);
	else request.set_armor(desired);
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_Equip));
}

void GameMenuUI::RenderEquipment(HDC dc) const
{
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	const auto& info = player->info;
	constexpr COLORREF cream = RGB(255, 244, 205);
	constexpr COLORREF green = RGB(44, 106, 65);
	constexpr COLORREF red = RGB(159, 47, 31);
	constexpr COLORREF ochre = RGB(207, 155, 91);
	static_assert(GearClose == std::size(Equipment::Items));
	Label(dc, 26, 234, 69, L"무기", _detailFont, Umber);
	Label(dc, 246, 454, 69, L"방어구", _detailFont, Umber);
	for (int i = 0; i < GearClose; ++i)
	{
		const auto item = Equipment::Items[i];
		const bool wearing = Equipped(info, item) == item;
		const bool selected = _selected == i;
		const auto rect = GearButton(i);
		const int x = rect.left - Left;
		const int y = rect.top - Top + (_pressed == i && _hot == i ? 1 : 0);

		Fill(dc, x, y, 208, 64, selected ? Ink : RGB(160, 107, 66));
		Fill(dc, x+1, y+1, 206, 62, selected ? Gold : cream);
		Fill(dc, x+3, y+3, 202, 58, selected ? Jade : RGB(249, 224, 179));
		Fill(dc, x+11, y+11, 42, 42, selected ? Ink : ochre);
		Fill(dc, x+12, y+12, 40, 40, cream);
		Fill(dc, x+14, y+14, 36, 36, RGB(235, 202, 157));
		SpriteAt(dc, GearSprites[i], x+16, y+16);
		Label(dc, x+62, x+203, y+20, GearNames[i], _bodyFont, selected ? cream : Ink, DT_LEFT);
		const auto bonus = std::format(L"{} +{}", Equipment::IsWeapon(item) ? L"공격력" : L"방어력",
			Equipment::Bonus(item));
		Label(dc, x+62, x+148, y+44, bonus, _detailFont, selected ? Gold : Umber, DT_LEFT);
		if (wearing)
		{
			Fill(dc, x+141, y+33, 57, 22, selected ? Gold : Jade);
			Label(dc, x+141, x+198, y+44, L"장착 중", _detailFont, selected ? Ink : cream);
		}
	}

	// Show the actual totals and only preview the slot that will change.
	const auto item = Equipment::Items[_selected];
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
	comparison(305, L"방어력", info.defence(), Equipment::IsArmor(item) ? delta : 0);
	// Show the server-confirmed outfit beside the numerical comparison.
	Fill(dc, 231, 314, 38, 4, RGB(224, 183, 132));
	Fill(dc, 237, 313, 26, 6, RGB(224, 183, 132));
	player->RenderPortrait(dc, 250, 317);
	const auto rect = GearButton(GearAction);
	const int x = rect.left - Left, y = rect.top - Top;
	const bool pressed = _pressed == GearAction && _hot == GearAction;
	const wchar_t* action = remove ? L"해제" : current == Protocol::GEAR_NONE ? L"장착" : L"교체";
	Label(dc, x-10, x+154, y-18, info.resting() ? L"침대에서 일어나세요" : GearNames[_selected],
		_detailFont, Ink);
	SpriteAt(dc, info.resting() ? L"ShopBuyDisabled" : pressed ? L"ShopBuyPressed" : L"ShopBuy", x, y);
	Label(dc, x, x+76, y+21, action, _bodyFont, cream);
	Label(dc, x+76, x+132, y+21, L"Space", _detailFont, Ink);
}
