#pragma once

#include "../Common/Skills.h"
#include <string>

class UI;
class QuickSlots;

// GameScene polls this overlay before the world tick and draws it after the HUD.
class GameMenuUI
{
public:
	enum class Action { Pass, Consume, MainMenu, Quit };

	GameMenuUI();
	~GameMenuUI();
	GameMenuUI(const GameMenuUI&) = delete;
	GameMenuUI& operator=(const GameMenuUI&) = delete;

	void CloseWorldMenu() { if (_page == Page::World) Dismiss(); }
	void Dismiss() { Show(Page::Closed); }
	bool IsOpen() const { return _page != Page::Closed; }
	bool IsCharacterOpen() const { return _page == Page::Character; }
	bool IsEquipmentOpen() const { return _page == Page::Equipment; }
	bool IsSkillOpen() const { return _page == Page::Skill; }
	void Bind(UI* miniMap, UI* inventory, UI* shop, QuickSlots& slots);
	Action Update();
	void Render(HDC dc) const;

private:
	enum class Page { Closed, Menu, Character, Equipment, Skill, World, Journal, Settings, Leave, Quit };
	static constexpr Page MenuPages[]{ Page::Closed, Page::Character, Page::Equipment, Page::Skill, Page::World, Page::Journal, Page::Settings, Page::Leave, Page::Quit };
	static RECT CharacterCloseButton();
	void RenderPlayerPage(HDC dc) const;
	static constexpr int GearClose = 10;
	static int MoveGearSelection(int index, int dx, int dy);
	static constexpr int GearAction = GearClose + 1;
	static RECT GearButton(int index);
	void ToggleEquipment(int index);
	void RenderEquipment(HDC dc) const;
	bool Confirming() const { return _page == Page::Leave || _page == Page::Quit; }
	bool PlayerPage() const { return IsCharacterOpen() || IsEquipmentOpen() || IsSkillOpen() || _page == Page::Journal; }
	void UpdateWorld(bool moved);
	void RenderWorld(HDC dc) const;
	static int JournalStart();
	void UpdateJournal();
	void RenderJournal(HDC dc) const;
	void UpdateSkills();
	void RenderSkills(HDC dc) const;
	void RenderSkillTray(HDC dc) const;
	int Count() const;
	RECT Bounds(int index) const;
	void Show(Page page, int selected = 0);
	void Back();
	Action Select(int index);

	// Non-owning. These windows survive map transfers and belong to Scene.
	UI* _miniMap = nullptr;
	UI* _inventory = nullptr;
	UI* _shop = nullptr;
	QuickSlots* _slots = nullptr;
	std::string _visitCode;
	uint64 _worldRevision = 0;
	const wchar_t* _worldMessage = nullptr;
	int _skillTab = 0;
	Skills::Id _dragSkill = Skills::None;
	POINT _dragStart{};
	bool _choosingSlot = false;
	Page _page = Page::Closed;
	bool _fromMenu = false;
	int _selected = 0;
	int _pressed = -1;
	int _hot = -1;
	POINT _mouse = { -1, -1 };
	HFONT _titleFont = nullptr;
	HFONT _bodyFont = nullptr;
	HFONT _detailFont = nullptr;
};
