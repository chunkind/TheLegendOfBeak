#pragma once
#include "../Common/Skills.h"
#include <array>
#include <string>

class Inven;
class MyPlayer;
class UI;

class QuickSlots
{
public:
	static constexpr int Top = GWinSizeY - 16 - 40;
	static constexpr int HintY = Top - 30;

	void Bind(Inven& inventory, UI& shop);
	void LoadBindings(const std::wstring& path, const MyPlayer& player);
	bool SaveUnavailable() const { return _saveUnavailable; }
	void Update(MyPlayer* player);
	void Render(HDC dc, MyPlayer& player, bool editingSkills = false);
	void RenderDrag(HDC dc, const MyPlayer& player) const;

	Skills::Id SkillAt(int slot) const { return slot >= 4 && slot < 8 ? _skills[slot - 4] : Skills::None; }
	int FindSkill(Skills::Id id) const;
	void AssignSkill(int slot, Skills::Id id);
	int SkillHit(POINT point) const;
	static int PressedSkillKey();
	static wchar_t Shortcut(int slot);
	static const wchar_t* SkillIcon(Skills::Id id, const MyPlayer& player);

private:
	int SlotX(int slot) const;
	int Hit(POINT point) const;
	void Layout(MyPlayer& player);
	void Activate(int slot, MyPlayer& player);
	void Drop(int to);

	// Store types, never bag indices. Depleting a stack compacts the inventory.
	using ItemTray = std::array<Protocol::ITEM_TYPE, 4>;
	using SkillTray = std::array<Skills::Id, 4>;
	static constexpr ItemTray DefaultItems{ Protocol::ITEM_TYPE_HP_POTION, Protocol::ITEM_TYPE_MP_POTION };
	static constexpr SkillTray DefaultSkills{ Skills::Basic };
	ItemTray _items = DefaultItems;
	SkillTray _skills = DefaultSkills;
	std::wstring _bindingsPath;
	bool _saveUnavailable = false;
	template<class Id> void Assign(std::array<Id, 4>& tray, int index, Id id);
	void SaveBindings();

	Inven* _inventory = nullptr;
	UI* _shop = nullptr;

	int _offset[2]{};
	int _hover = -1;
	int _pressed = -1;
	Protocol::ITEM_TYPE _bagItem = Protocol::ITEM_TYPE_NONE;
	POINT _start{};
	bool _dragging = false;
	ULONGLONG _flashUntil[8]{};
};
