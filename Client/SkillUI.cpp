#include "pch.h"
#include "GameMenuUI.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "PlayerPage.h"
#include "QuickSlots.h"
#include "SceneMgr.h"
#include "UI.h"

using namespace PaperUI;

namespace
{
	enum Group { All, Common, Martial, Archery };
	constexpr const wchar_t* Tabs[]{ L"전체", L"공통", L"격투", L"궁술" };
	constexpr const wchar_t* Names[]{ L"", L"기본 공격", L"응급처치", L"강펀치", L"집중 사격", L"회피" };
	constexpr Group Groups[]{ All, Common, Common, Martial, Archery, Common };
	static_assert(std::size(Names) == Skills::Count && std::size(Groups) == Skills::Count);

	struct SkillList
	{
		Skills::Id rows[Skills::Count - 1]{};
		int count = 0;
		explicit SkillList(int tab)
		{
			for (int i = 1; i < Skills::Count; ++i)
				if (tab == All || Groups[i] == tab)
					rows[count++] = static_cast<Skills::Id>(i);
		}
	};

	constexpr int TabCount = int(std::size(Tabs));
	constexpr int Close = 0, FirstTab = 1, FirstRow = FirstTab + TabCount;
	constexpr int Register = FirstRow + Skills::Count - 1, Upgrade = Register + 1, FirstSlot = Upgrade + 1;
	constexpr RECT RegisterRect{ 245, 247, 443, 279 };
	constexpr RECT UpgradeRect{ 314, 299, 454, 333 };
	RECT TabRect(int i) { return { 26 + 108*i, 64, 130 + 108*i, 92 }; }
	RECT RowRect(int i) { return { 26, 98 + 38*i, 222, 134 + 38*i }; }

	constexpr COLORREF Cream = RGB(255,244,205);
	constexpr COLORREF Ochre = RGB(190,135,80);
	constexpr COLORREF Red = RGB(157,53,32);
	constexpr COLORREF Muted = RGB(123,102,85);

	void Box(HDC dc, RECT r, COLORREF edge, COLORREF light, COLORREF face)
	{
		const int w = r.right - r.left, h = r.bottom - r.top;
		Fill(dc, r.left, r.top, w, h, edge);
		Fill(dc, r.left+1, r.top+1, w-2, h-2, light);
		Fill(dc, r.left+2, r.top+2, w-4, h-4, face);
	}

	std::wstring Effect(Skills::Id id, int rank)
	{
		const int power = Skills::Power(id, rank);
		if (id == Skills::Heal) return std::format(L"체력 {} 회복", power);
		if (id == Skills::Dodge) return std::format(L"{:.1f}초간 피해 회피", power / 1000.f);
		return std::format(L"추가 공격력 +{}", power);
	}
}

void GameMenuUI::UpdateSkills()
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const SkillList list(_skillTab);
	const POINT local{ _mouse.x - Left, _mouse.y - Top };
	const int slot = _slots->SkillHit(_mouse);
	auto inside = [local](RECT r) { return ::PtInRect(&r, local); };
	const auto close = CharacterCloseButton();
	_hot = ::PtInRect(&close, _mouse) ? Close : -1;
	for (int i = 0; i < TabCount; ++i)
		if (inside(TabRect(i))) _hot = FirstTab + i;
	for (int i = 0; i < list.count; ++i)
		if (inside(RowRect(i))) _hot = FirstRow + i;
	if (inside(RegisterRect)) _hot = Register;
	if (inside(UpgradeRect)) _hot = Upgrade;
	if (slot >= 4) _hot = FirstSlot + slot - 4;

	auto changeTab = [&](int index)
	{
		_skillTab = (index + TabCount) % TabCount;
		_selected = 0;
		_choosingSlot = false;
		_dragSkill = Skills::None;
		_pressed = -1;
	};
	if (down(KeyType::Left) || down(KeyType::A)) return changeTab(_skillTab - 1);
	if (down(KeyType::Right) || down(KeyType::D)) return changeTab(_skillTab + 1);

	const bool up = down(KeyType::Up) || down(KeyType::W);
	if (up || down(KeyType::Down) || down(KeyType::S))
	{
		_selected = (_selected + list.count + (up ? -1 : 1)) % list.count;
		_choosingSlot = false;
		_dragSkill = Skills::None;
		_pressed = -1;
	}

	if (down(KeyType::LeftMouse))
	{
		_pressed = _hot;
		_dragStart = _mouse;
		if (_hot >= FirstRow && _hot < Register)
		{
			_selected = _hot - FirstRow;
			_choosingSlot = false;
		}
	}
	const auto id = list.rows[_selected];
	const bool learned = player->SkillRank(id) > 0;
	if (_pressed >= FirstRow && _pressed < Register && learned && input->IsMouseInViewport() &&
		(abs(_mouse.x - _dragStart.x) > 3 || abs(_mouse.y - _dragStart.y) > 3))
		_dragSkill = id;

	if (down(KeyType::RightMouse))
	{
		if (slot >= 4) _slots->AssignSkill(slot, Skills::None);
		_choosingSlot = false;
		_dragSkill = Skills::None;
		_pressed = -1;
		return;
	}

	int clicked = -1;
	int target = QuickSlots::PressedSkillKey();
	if (input->GetButtonUp(KeyType::LeftMouse))
	{
		if (_dragSkill != Skills::None) target = slot;
		else if (_pressed == _hot) clicked = _hot;
		_pressed = -1;
		_dragSkill = Skills::None;
	}
	if (clicked == Close) return Show(Page::Closed);
	if (clicked >= FirstTab && clicked < FirstRow) return changeTab(clicked - FirstTab);
	if (clicked == Upgrade || down(KeyType::U))
	{
		player->UpgradeSkill(id);
		return;
	}
	if (!learned) return;
	if (clicked == Register || down(KeyType::SpaceBar) || down(KeyType::Enter))
		_choosingSlot = !_choosingSlot;
	if (clicked >= FirstSlot) target = slot;
	if (target >= 4)
	{
		_pressed = -1;
		_dragSkill = Skills::None;
		_slots->AssignSkill(target, id);
		_choosingSlot = false;
	}
}

void GameMenuUI::RenderSkills(HDC dc) const
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	const SkillList list(_skillTab);
	for (int i = 0; i < TabCount; ++i)
	{
		const RECT r = TabRect(i);
		const bool current = i == _skillTab;
		Box(dc, r, current ? Ink : Ochre, current ? Gold : Cream,
			current ? Jade : _hot == FirstTab+i ? Cream : RGB(237,199,147));
		Label(dc, r.left, r.right, 78, Tabs[i], _detailFont, current ? Cream : Umber);
	}

	// The rule printed on the original paper sits behind both panels.
	Fill(dc, 26, 98, 428, 188, RGB(249,224,179));
	for (int i = 0; i < list.count; ++i)
	{
		const auto id = list.rows[i];
		const int rank = player->SkillRank(id);
		const int slot = _slots->FindSkill(id);
		const bool selected = _selected == i;
		const RECT r = RowRect(i);
		const int y = r.top + 18;
		Box(dc, r, selected ? Ink : Ochre, selected ? Gold : Cream,
			selected ? Jade : _hot == FirstRow+i ? Cream : RGB(245,216,168));
		UI::DrawSprite(dc, rank ? QuickSlots::SkillIcon(id, *player) : L"SkillLock", 29, y-16);
		Label(dc, 68, 151, y, Names[id], _detailFont, selected ? Cream : rank ? Ink : Muted, DT_LEFT);
		Label(dc, 144, slot >= 4 ? 191 : 212, y, rank ? std::format(L"Lv.{}", rank) : L"미습득",
			_detailFont, selected ? Gold : rank ? Umber : Muted, DT_RIGHT);
		if (slot >= 4)
		{
			Fill(dc, 196, y-10, 20, 20, selected ? Gold : Jade);
			Label(dc, 196, 216, y, std::wstring(1, QuickSlots::Shortcut(slot)), _detailFont, selected ? Ink : Cream);
		}
	}
	for (int i = list.count; i < Skills::Count - 1; ++i)
		Fill(dc, 30, RowRect(i).bottom-1, 188, 1, RGB(219,176,122));

	const auto id = list.rows[_selected];
	const int rank = player->SkillRank(id);
	const int slot = _slots->FindSkill(id);
	const bool basic = id == Skills::Basic;
	const bool maxed = rank == Skills::MaxRank(id);
	const bool compatible = Skills::Compatible(id, player->info.weapon());
	const bool canUpgrade = player->CanUpgrade(id);
	Box(dc, {232,98,454,286}, Ochre, Cream, RGB(255,235,197));
	Box(dc, {244,108,284,148}, Umber, Gold, Jade);
	UI::DrawSprite(dc, QuickSlots::SkillIcon(id, *player), 248, 112);
	Label(dc, 292, 390, 128, Names[id], _bodyFont, Ink, DT_LEFT);
	Label(dc, 390, 442, 128, Tabs[Groups[id]], _detailFont, Jade, DT_RIGHT);
	Fill(dc, 245, 155, 196, 1, Ochre);
	Label(dc, 245, 327, 172, std::format(L"마나  {}", Skills::Mana(id)), _detailFont, RGB(46,85,125), DT_LEFT);
	Label(dc, 326, 442, 172, basic ? L"재사용 대기 없음" :
		std::format(L"재사용  {}초", Skills::CooldownMs(id) / 1000), _detailFont, Umber, DT_RIGHT);
	std::wstring text, detail;
	switch (id)
	{
	case Skills::Basic:
		text = L"장착한 무기로 공격합니다.";
		detail = player->UsesBow() ? L"현재 공격  ·  활" :
			player->info.weapon() == Protocol::GEAR_GLOVES ? L"현재 공격  ·  권투 장갑" : L"현재 공격  ·  맨주먹";
		break;
	case Skills::Heal: text = L"상처에 붕대를 감습니다."; break;
	case Skills::Punch: text = compatible ? L"바로 앞의 적을 칩니다." : L"활을 해제해야 사용 가능"; break;
	case Skills::Shot:
		text = compatible ? std::format(L"앞 {}칸 내 첫 적을 쏩니다.", Skills::Range(id)) :
			std::format(L"활 전용  ·  사거리 {}칸", Skills::Range(id));
		break;
	case Skills::Dodge: text = L"재빨리 공격을 피합니다."; break;
	}
	if (!basic) detail = Effect(id, rank ? rank : 1);
	Label(dc, 241, 445, 201, text, _detailFont, compatible ? Ink : Red);
	Label(dc, 241, 445, 224, detail, _detailFont, Jade);
	Box(dc, RegisterRect, rank ? Ink : Muted, rank ? Gold : Cream,
		!rank ? RGB(193,175,146) : _choosingSlot || _hot == Register ? RGB(44,108,94) : Jade);
	const std::wstring action = !rank ? L"습득 후 등록 가능" : _choosingSlot ? L"등록할 칸을 선택하세요" :
		slot < 4 ? L"퀵슬롯 등록" : std::format(L"퀵슬롯  [ {} ]  ·  변경", QuickSlots::Shortcut(slot));
	Label(dc, 246, 442, 263, action, _detailFont, rank ? Cream : Ink);

	Fill(dc, 26, 292, 428, 1, Ochre);
	Label(dc, 26, 158, 316, std::format(L"스킬 포인트  {}", player->SkillPoints()), _detailFont, Jade, DT_LEFT);
	const auto next = basic ? std::wstring(L"무기 자동 전환") : maxed ? std::wstring(L"최고 단계") :
		!rank ? std::wstring(L"레벨업마다 1점") : id == Skills::Dodge ?
		std::format(L"다음  회피 {:.1f}초", Skills::Power(id, rank+1) / 1000.f) : L"다음  " + Effect(id, rank+1);
	Label(dc, 147, 308, 316, next, _detailFont, Umber);
	Box(dc, UpgradeRect, canUpgrade ? Ink : Ochre, canUpgrade ? Gold : Cream,
		canUpgrade ? (_hot == Upgrade ? RGB(189,67,37) : Red) : RGB(223,199,163));
	Label(dc, 315, 453, 316, basic ? L"기본 기술" : maxed ? L"강화 완료" :
		rank ? L"강화 1점  [U]" : L"습득 1점  [U]",
		_detailFont, canUpgrade ? Cream : Muted);
}

void GameMenuUI::RenderSkillTray(HDC dc) const
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return;
	const int saved = ::SaveDC(dc);
	if (!saved) return;
	_slots->Render(dc, *player, true);
	::SetBkMode(dc, TRANSPARENT);
	::SetTextAlign(dc, TA_LEFT | TA_TOP);
	Box(dc, { 187, 494, 613, 526 }, Ink, Ochre, Jade);
	const bool picking = _choosingSlot || _dragSkill != Skills::None;
	Label(dc, 190, 610, 510, picking ? L"오른쪽 칸을 선택하거나  J  K  L  ;  키를 누르세요" :
		L"드래그 또는  J  K  L  ;  키로 등록     ·     우클릭 해제", _detailFont, picking ? Gold : Cream);
	if (_dragSkill != Skills::None && GET(InputMgr)->IsMouseInViewport())
		UI::DrawSprite(dc, QuickSlots::SkillIcon(_dragSkill, *player), _mouse.x-16, _mouse.y-16);
	::RestoreDC(dc, saved);
}
