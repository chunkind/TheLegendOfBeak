#include "pch.h"
#include "QuickSlots.h"
#include "InputMgr.h"
#include "Inven.h"
#include "MyPlayer.h"
#include "SceneMgr.h"
#include <algorithm>

namespace
{
	constexpr int Size = 40;
	constexpr int Stride = Size + 4;
	constexpr int GroupWidth = 3 * Stride + Size;
	constexpr int Gap = 16;
	constexpr int Left = GWinSizeX / 2 - Gap / 2 - GroupWidth;
	constexpr KeyType Keys[]{ KeyType::KEY_1, KeyType::KEY_2, KeyType::KEY_3, KeyType::KEY_4,
		KeyType::J, KeyType::K, KeyType::L, KeyType::Semicolon };
	constexpr wchar_t Labels[] = L"1234JKL;";
	static_assert(std::size(Labels) == std::size(Keys) + 1);

	int BagIndex(const MyPlayer& player, Protocol::ITEM_TYPE type)
	{
		const auto& bag = player.GetInventory();
		for (int i = 0; i < bag.size(); ++i)
			if (bag[i].item_type() == type && bag[i].count()) return i;
		return -1;
	}
}

const wchar_t* QuickSlots::SkillIcon(Skills::Id id, const MyPlayer& player)
{
	switch (id)
	{
	case Skills::Heal: return L"SkillHeal";
	case Skills::Punch: return L"SkillPunch";
	case Skills::Shot: return L"SkillShot";
	case Skills::Dodge: return L"SkillDodge";
	case Skills::Basic:
		if (player.UsesBow()) return L"QuickBow";
		if (player.info.weapon() == Protocol::GEAR_GLOVES) return L"QuickGloves";
		return L"QuickFist";
	default: return L"SkillLock";
	}
}

int QuickSlots::PressedSkillKey()
{
	for (int i = 4; i < std::size(Keys); ++i)
		if (GET(InputMgr)->GetButtonDown(Keys[i])) return i;
	return -1;
}

wchar_t QuickSlots::Shortcut(int slot)
{
	return slot >= 0 && slot < std::size(Keys) ? Labels[slot] : L' ';
}

int QuickSlots::SkillHit(POINT point) const
{
	const int slot = Hit(point);
	return slot >= 4 ? slot : -1;
}

int QuickSlots::FindSkill(Skills::Id id) const
{
	for (int i = 4; i < std::size(Keys); ++i)
		if (SkillAt(i) == id) return i;
	return -1;
}

void QuickSlots::LoadBindings(const QuickSlotStore& store, const MyPlayer& player)
{
	_items = DefaultItems;
	_skills = DefaultSkills;
	_store = store;
	const bool loaded = _store.Load(_items, _skills);
	_saveUnavailable = !_store.Available();
	if (!loaded) return;

	for (auto& item : _items)
		if (!Inven::IsConsumable(item)) item = Protocol::ITEM_TYPE_NONE;

	// Validate equipped skills only after the first server rank snapshot.
	for (auto& id : _skills)
		if (id != Skills::None && !player.SkillRank(id)) id = Skills::None;
}

void QuickSlots::SaveBindings()
{
	if (_store.Available()) _saveUnavailable = !_store.Save(_items, _skills);
}

template<class Id>
void QuickSlots::Assign(std::array<Id, 4>& tray, int index, Id id)
{
	if (tray[index] == id)
	{
		if (_saveUnavailable) SaveBindings();
		return;
	}
	// Moving an existing binding exchanges the two keys in one write. Clearing never swaps.
	if (id != Id{})
	{
		auto previous = std::find(tray.begin(), tray.end(), id);
		if (previous != tray.end()) *previous = tray[index];
	}
	tray[index] = id;
	SaveBindings();
}

void QuickSlots::AssignSkill(int slot, Skills::Id id)
{
	if (slot < 4 || slot >= std::size(Keys) || id < Skills::None || id >= Skills::Count) return;
	Assign(_skills, slot - 4, id);
	_flashUntil[slot] = ::GetTickCount64() + 120;
}

int QuickSlots::SlotX(int slot) const
{
	const int group = slot / 4;
	return Left + group * (GroupWidth + Gap) + (slot % 4) * Stride + _offset[group];
}

int QuickSlots::Hit(POINT point) const
{
	if (point.y < Top || point.y >= Top + Size) return -1;
	for (int i = 0; i < std::size(Keys); ++i)
		if (point.x >= SlotX(i) && point.x < SlotX(i) + Size) return i;
	return -1;
}

void QuickSlots::Layout(MyPlayer& player)
{
	// The camera stops at the map edge. Open a path for the player without changing the world scale.
	// Keep using the last drawn hit boxes during a click or drag.
	if (_pressed >= 0 || _bagItem != Protocol::ITEM_TYPE_NONE) return;
	const auto relative = player.GetPos() - GET(SceneMgr)->GetCameraPos();
	const int x = GWinSizeX / 2 + int(relative.x);
	const int y = GWinSizeY / 2 + int(relative.y);
	const int spread = std::clamp(y - (Top - 64), 0, 40);
	constexpr int margin = 40; // Half of a 64px pose plus clearance.
	constexpr int minSide = GroupWidth + margin + 8;
	if (x < minSide || x > GWinSizeX - minSide)
	{
		// Near a corner both trays fit on the same side of the actor.
		const int shift = x < minSide ? (std::max)(0, x + margin - Left) :
			(std::min)(0, x - margin - (GWinSizeX - Left));
		_offset[0] = _offset[1] = shift * spread / 40;
	}
	else
	{
		_offset[0] = (std::min)(0, x - margin - (Left + GroupWidth)) * spread / 40;
		_offset[1] = (std::max)(0, x + margin - (GWinSizeX - Left - GroupWidth)) * spread / 40;
	}
}

void QuickSlots::Bind(Inven& inventory, UI& shop)
{
	_inventory = &inventory;
	_shop = &shop;
}

void QuickSlots::Activate(int slot, MyPlayer& player)
{
	_flashUntil[slot] = ::GetTickCount64() + 120;
	if (slot >= 4)
		player.QueueSkill(SkillAt(slot));
	else if (_items[slot] != Protocol::ITEM_TYPE_NONE)
		_inventory->UseItem(BagIndex(player, _items[slot]));
}

void QuickSlots::Drop(int to)
{
	if (to < 0) return;
	if (_bagItem != Protocol::ITEM_TYPE_NONE && to < 4)
		Assign(_items, to, _bagItem);
	else if (_pressed >= 0 && _pressed < 4 && to < 4)
		Assign(_items, to, _items[_pressed]);
	else if (_pressed >= 4 && to >= 4)
		AssignSkill(to, SkillAt(_pressed));
}

void QuickSlots::Update(MyPlayer* player)
{
	_hover = -1;
	auto* input = GET(InputMgr);
	const bool active = player && _inventory && !_shop->IsVisible();
	if (active)
	{
		const auto mouse = input->GetMousePos();
		const bool overBag = _inventory->IsVisible() && _inventory->IsMouseInRect();
		if (input->IsMouseInViewport() && !overBag)
			_hover = Hit(mouse);

		for (int i = 0; i < std::size(Keys); ++i)
			if (input->GetButtonDown(Keys[i])) Activate(i, *player);

		if (input->GetButtonDown(KeyType::LeftMouse))
		{
			_start = mouse;
			_pressed = _hover;
			const int index = _inventory->HoveredSlot();
			if (index >= 0 && index < player->GetInventory().size())
			{
				const auto item = player->GetInventory()[index].item_type();
				if (Inven::IsConsumable(item)) _bagItem = item;
			}
		}
		const bool fromBag = _bagItem != Protocol::ITEM_TYPE_NONE;
		const bool movable = fromBag || SkillAt(_pressed) != Skills::None ||
			(_pressed >= 0 && _pressed < 4 && _items[_pressed] != Protocol::ITEM_TYPE_NONE);
		if (movable && (abs(mouse.x - _start.x) > 3 || abs(mouse.y - _start.y) > 3))
			_dragging = true;

		if (input->GetButtonUp(KeyType::LeftMouse))
		{
			if (_dragging) Drop(_hover);
			else if (_hover >= 0 && _hover == _pressed) Activate(_hover, *player);
		}
		if (!_dragging && _hover >= 0 && input->GetButtonDown(KeyType::RightMouse))
		{
			if (_hover < 4) Assign(_items, _hover, Protocol::ITEM_TYPE_NONE);
			else AssignSkill(_hover, Skills::None);
		}
		if ((!fromBag || _inventory->IsVisible()) &&
			(input->GetButtonDown(KeyType::LeftMouse) || input->GetButton(KeyType::LeftMouse)))
			return;
	}

	// A release outside the viewport or while another window owns input cancels the drag.
	_pressed = -1;
	_bagItem = Protocol::ITEM_TYPE_NONE;
	_dragging = false;
}

namespace
{
	constexpr COLORREF Ink = RGB(48, 28, 32);
	constexpr COLORREF Wood = RGB(119, 60, 39);
	constexpr COLORREF Copper = RGB(183, 102, 52);
	constexpr COLORREF Gold = RGB(255, 213, 123);
	constexpr COLORREF Cream = RGB(255, 240, 191);
	constexpr COLORREF Jade = RGB(27, 67, 65);

	void Fill(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		const RECT rect{ x, y, x + w, y + h };
		::SetDCBrushColor(dc, color);
		::FillRect(dc, &rect, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	void Bevel(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		Fill(dc, x + 2, y, w - 4, h, color);
		Fill(dc, x, y + 2, w, h - 4, color);
		Fill(dc, x + 1, y + 1, w - 2, h - 2, color);
	}

	void DrawTray(HDC dc, int x, int y)
	{
		Bevel(dc, x-4, y-4, GroupWidth+8, Size+10, Ink);
		Bevel(dc, x-3, y-3, GroupWidth+6, Size+8, Wood);
		Bevel(dc, x-3, y-3, GroupWidth+6, Size+6, Copper);
		Fill(dc, x-1, y-3, GroupWidth+2, 1, Gold);
		Fill(dc, x, y+Size+2, GroupWidth, 1, Wood);
		for (int i = 1; i < 4; ++i)
		{
			const int seam = x + i*Stride - 2;
			Fill(dc, seam, y+2, 1, Size-4, Wood);
			for (int sy : { y+3, y+Size-6 })
			{
				Fill(dc, seam-1, sy, 2, 3, Wood);
				Fill(dc, seam-1, sy, 2, 2, Gold);
			}
		}
	}

	struct SlotFont
	{
		HFONT handle = ::CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Consolas");
		~SlotFont() { ::DeleteObject(handle); }
	};

	void Badge(HDC dc, int x, int y, const wchar_t* text, int length, COLORREF paper, COLORREF ink)
	{
		const int w = 6 + length * 8;
		Bevel(dc, x, y, w, 15, Ink);
		Bevel(dc, x+1, y+1, w-2, 13, paper);
		RECT r{ x, y-1, x+w, y+15 };
		::SetTextColor(dc, ink);
		::DrawTextW(dc, text, length, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
	}
}

void QuickSlots::Render(HDC dc, MyPlayer& player, bool editingSkills)
{
	if (!_inventory || _shop->IsVisible()) return;
	if (editingSkills)
	{
		_offset[0] = _offset[1] = 0;
		_hover = GET(InputMgr)->IsMouseInViewport() ? SkillHit(GET(InputMgr)->GetMousePos()) : -1;
	}
	else
		Layout(player);
	const int saved = ::SaveDC(dc);
	if (!saved) return;
	static const SlotFont font;
	::SelectObject(dc, font.handle);
	::SetTextAlign(dc, TA_LEFT | TA_TOP);
	::SetBkMode(dc, TRANSPARENT);
	DrawTray(dc, SlotX(0), Top);
	DrawTray(dc, SlotX(4), Top);
	const auto now = ::GetTickCount64();
	for (int i = 0; i < std::size(Keys); ++i)
	{
		const int x = SlotX(i);
		const bool item = i < 4;
		const auto skill = SkillAt(i);
		const bool filled = item ? _items[i] != Protocol::ITEM_TYPE_NONE : skill != Skills::None;
		const bool down = now < _flashUntil[i] || i == _pressed;
		const bool hot = i == _hover && (!_dragging || item == (_pressed < 4));
		const int y = Top + (down ? 1 : 0);
		const auto shade = item ? RGB(153,91,53) : RGB(14,42,45);
		const auto light = item ? Cream : RGB(87,147,137);
		const auto fill = item ? RGB(239,198,142) : Jade;
		Bevel(dc, x, y, Size, Size, Ink);
		Bevel(dc, x+1, y+1, Size-2, Size-2, hot || down ? Gold : light);
		Bevel(dc, x+2, y+2, Size-4, Size-4, shade);
		Bevel(dc, x+3, y+4, Size-6, Size-7, fill);

		if (!filled)
		{
			const auto cross = item ? RGB(201,147,94) : RGB(52,102,95);
			Fill(dc, x+17, y+20, 7, 1, cross);
			Fill(dc, x+20, y+17, 1, 7, cross);
		}
		else if (item)
		{
			const int index = BagIndex(player, _items[i]);
			const auto count = index < 0 ? 0u : player.GetInventory()[index].count();
			UI::DrawItemIcon(dc, _items[i], x+4, y+4);
			if (!count)
				Utils::DrawRectAlpha(dc, { float(x+20),float(y+20) }, 32, 32, fill, 124);
			else
				_inventory->RenderCooldown(dc, _items[i], x+4, y+4);
			const auto label = count > 999 ? L"1k+" : std::to_wstring(count);
			const int length = int(label.size());
			Badge(dc, x+33-8*length, y+25, label.c_str(), length, Wood, count ? Cream : RGB(255,167,135));
		}
		else
		{
			UI::DrawSprite(dc, SkillIcon(skill, player), x+4, y+4);
			const int remaining = player.CooldownMs(skill);
			if (!Skills::Compatible(skill, player.info.weapon()) || !player.SkillRank(skill))
			{
				Utils::DrawRectAlpha(dc, { float(x+20),float(y+20) }, 32, 32, fill, 170);
				Badge(dc, x+25, y+25, L"X", 1, Wood, RGB(255,183,135));
			}
			else if (remaining > 0)
			{
				UI::DrawCooldownShade(dc, x+4, y+4, float(remaining) / Skills::CooldownMs(skill));
				const auto seconds = std::to_wstring((remaining + 999) / 1000);
				Badge(dc, x+25, y+25, seconds.c_str(), int(seconds.size()), Ink, Gold);
			}
			else if (player.GetStat().mp < Skills::Mana(skill))
			{
				Utils::DrawRectAlpha(dc, { float(x+20),float(y+20) }, 32, 32, fill, 140);
				Badge(dc, x+17, y+25, L"MP", 2, Ink, RGB(129,200,255));
			}
		}

		Badge(dc, x, y, Labels+i, 1, down ? Gold : item ? Wood : Jade, down ? Ink : Cream);
	}
	if (editingSkills)
		Utils::DrawRectAlpha(dc, { float(SlotX(0) + GroupWidth/2), float(Top + 21) }, GroupWidth+8, 50, Ink, 108);
	::RestoreDC(dc, saved);
}

void QuickSlots::RenderDrag(HDC dc, const MyPlayer& player) const
{
	const auto* input = GET(InputMgr);
	if (!_dragging || !input->IsMouseInViewport() || _shop->IsVisible()) return;
	const auto p = input->GetMousePos();
	if (_pressed >= 4)
		UI::DrawSprite(dc, SkillIcon(SkillAt(_pressed), player), p.x-16, p.y-16);
	else
		UI::DrawItemIcon(dc, _pressed < 0 ? _bagItem : _items[_pressed], p.x-16, p.y-16);
}
