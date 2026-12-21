#pragma once
#include "Scene.h"
#include "GameResources.h"
#include "Tilemap.h"
#include "../Common/VillageMap.h"
#include <map>
#include <optional>

class SpriteActor;
class Sprite;

class MapEditScene : public Scene
{
	using Super = Scene;
	using Id = VillageMap::Id;
	using Offset = VillageMap::PlacementOffset;
	using PropKey = VillageMap::DrawOrderKey;
	using Portal = VillageMap::Portal;

public:
	~MapEditScene() override;
	void Init() override;
	void Update() override;
	void Render(HDC hdc) override;
	Vec2 GetPos() { return _pos; }
	bool HasEdits() const;

private:
	// A stroke contains each changed cell once. A link edit can also affect its reverse.
	struct Change
	{
		std::vector<Vec2Int> cells;
		std::vector<std::pair<int, int>> floorCells;
		std::vector<Portal> links;
		VillageMap::DrawOrderKey prop;
		int order = 0;
		Offset offset;
		bool togglePlacement = false;
		std::optional<VillageMap::AddedPlacement> addition;
	};
	struct History
	{
		std::vector<Change> undo, redo;
		void Push(Change change);
	};
	struct MapDraft
	{
		Tilemap tiles;
		Vec2 scroll = {};
		History history;
		bool dirty = false;
		VillageMap::FloorTiles floorTiles, savedFloor;
		History floorHistory;
		int floorBrush = 0;
		bool floorDirty = false, floorLoadFailed = false;
		VillageMap::DrawOrders orders, savedOrders;
		History orderHistory;
		bool orderDirty = false, orderLoadFailed = false;
		VillageMap::PlacementLayout positions, savedPositions;
		History positionHistory;
		bool positionDirty = false, positionLoadFailed = false;
	};

	enum class Mode { Collision, Portals, Order, Position, Floor };
	enum class FloorTool { Paint, Pick, Reset };
	enum class Action
	{
		MainMenu, MapList, PickMap, Previous, Next, OpenFile, Settings, Undo, Redo, Reload, Save,
		Collision, Portals, Order, Position, Lower, AutoOrder, Raise, Preview, Nudge, ResetPosition, Overlay,
		OpenPalette, Duplicate, DeleteProp, CancelPlacement,
		Floor, FloorSample, FloorPick, FloorReset,
		Brush, Direction, Pair, Erase, Focus, Cancel, Spawn, Merchant, Pan, Grid
	};
	struct Button
	{
		Action action;
		RECT rect;
		std::wstring label;
		unsigned value = 0;
		bool selected = false;
		bool enabled = true;
	};
	enum class Drag { None, Pan, Mini, Paint, Prop };

	void ShowMap(Id id);
	void ScrollTo(Vec2 pos);
	void Center(int x, int y);
	void FocusPortal();
	POINT Mouse() const;
	Vec2Int CursorCell() const;
	void HandleInput();
	void Activate(Action action, unsigned value = 0);
	void DragMouse();
	void FinishDrag();
	void PaintCell(Vec2Int cell);
	std::array<int, 5> FloorSamples() const;
	void DrawFloorSample(HDC dc, int x, int y, int source) const;
	void DrawFloorCursor(HDC dc, Vec2Int cell) const;
	void PickFloor(Vec2Int cell);
	void PaintFloor(Vec2Int cell);
	void SwapFloorStroke(Change& stroke);
	void SaveOrReloadFloor(bool reload);
	void EditPortal(Vec2Int cell, bool remove);
	void ApplyPlacements();
	void BuildPalette();
	void DrawPalette(HDC hdc) const;
	void HandlePaletteInput();
	void PickPaletteItem(SpriteActor* source, bool restore);
	void SyncAdditions(bool reload = false);
	bool CanEditProp() const;
	void SelectProp(const PropKey& key);
	void TogglePlacement(Change& change);
	void EditPlacement(Change change);
	void DuplicateProp();
	void DeleteProp();
	Offset PlacementShift(Vec2Int cell) const;
	void PlaceProp(Vec2Int cell, bool repeat);
	void DrawPlacementPreview(HDC hdc, Vec2Int cell) const;
	Offset SelectedOffset() const;
	Offset LimitPosition(Offset offset) const;
	void ChangePosition(Offset offset);
	void SaveOrReloadPositions(bool reload);
	void FinishPropDrag(bool cancel);
	void ChangeOrder(int order);
	SpriteActor* PickProp(POINT mouse, SpriteActor* after) const;
	void DrawSelection(HDC hdc) const;
	void RevealSelection();
	void SaveOrReloadOrders(bool reload);
	void Undo(bool redo);
	void RefreshDirty();
	void SaveOrReload(bool reload);
	void CancelTool();

	std::vector<Button> Buttons(bool menu) const;
	void DrawPanel(HDC hdc);
	void DrawMiniMap(HDC hdc);
	static constexpr RECT Mini = { 588, 90, 788, 290 };
	RECT MiniBounds() const;
	static constexpr size_t PageSize = 8;
	std::map<Id, MapDraft> _maps;
	Id _mapId = 0;
	Vec2 _pos = {};
	std::vector<Portal> _portals;
	std::optional<Portal> _source;
	History _linkHistory;
	size_t _nextPortal = 0;
	char _direction = 'L';
	int _brush = -1;
	Mode _mode = Mode::Collision;
	bool _portalsDirty = false, _pair = false, _erase = false;
	GameResources::PropIndex _propKeys;
	std::unordered_map<Actor*, Vec2> _origins;
	Offset _dragStart, _dragOffset;
	bool _cycleOnClick = false, _overlay = false;
	std::vector<Actor*> _placementOrder;
	size_t _originalCount = 0;
	std::map<PropKey, SpriteActor*> _originals, _copies;
	PlacementShadows* _shadows = nullptr;
	MapFloor* _floor = nullptr;
	FloorTool _floorTool = FloorTool::Paint;
	std::vector<SpriteActor*> _palette;
	int _palettePage = 0, _paletteTab = 0;
	bool _paletteOpen = false;
	SpriteActor* _placing = nullptr;
	SpriteActor* _selected = nullptr;
	SpriteActor* _preview = nullptr;
	Sprite* _playerPreview = nullptr;
	bool _previewOn = false;
	Vec2Int _previewCell{ -1, -1 };
	bool _pan = false, _grid = true, _confirmReload = false, _menu = false;
	bool _returnToMenu = false;
	size_t _page = 0;
	Drag _drag = Drag::None;
	bool _middle = false;
	POINT _anchor{};
	Vec2 _startScroll{};
	Vec2Int _previous = { -1, -1 };
	int _paintValue = 0;
	Change _stroke;
	std::wstring _message;
	HFONT _font = nullptr, _bold = nullptr, _small = nullptr;
};
