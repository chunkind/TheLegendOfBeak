#pragma once

#include <array>
#include <filesystem>
#include <bitset>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace VillageMap
{
	constexpr int CellSize = 32;
	constexpr int Width = 100;
	constexpr int Height = 100;
	using Id = unsigned;
	constexpr Id HillVillageId = 1;
	constexpr Id Neuti95Id = 3;
	constexpr Id BlueHouseId = 4;
	constexpr bool HasYardGate(Id id) { return id == HillVillageId || id == Neuti95Id; }
	constexpr int HomeWidth = 19;
	constexpr int HomeHeight = 12;
	constexpr Id SchoolFirstId = 5;
	constexpr Id SchoolSecondId = 6;
	constexpr Id EunhaMarketId = 7;
	constexpr Id ArcadeId = 8;
	constexpr Id NorthForestId = 9;
	constexpr Id StationeryId = 10, BarberId = 11;
	constexpr Id FirstNeighborHome = 12, LastNeighborHome = 20;
	constexpr Id FirstHillHome = 21, LastHillHome = 30;
	constexpr Id HillBarberId = 31, HillMarketId = 32, HillStationeryId = 33, HillArcadeId = 34;
	constexpr Id OldHouseFirstId = 35, OldHouseSecondId = 36, OldHouseRoofId = 37;
	constexpr Id HeroHomeId = 38; // The player lives in the room on the radio house roof.
	constexpr Id ArcheryGymId = 39;
	constexpr int ArcheryOfficeWidth = 11;
	constexpr int ArcheryOfficeHeight = 9;
	constexpr Id StreetViewMaps[]{ OldHouseRoofId, HeroHomeId };
	constexpr bool HasStreetView(Id id)
	{
		for (Id map : StreetViewMaps)
			if (map == id) return true;
		return false;
	}
	constexpr int NorthForestWidth = 48;
	constexpr int NorthForestHeight = 32;
	constexpr int ShopWidth = 19;
	constexpr int ShopHeight = 12;
	constexpr int SchoolWidth = 43;
	constexpr int SchoolHeight = 22;
	constexpr bool IsSchool(Id id) { return id == SchoolFirstId || id == SchoolSecondId; }
	constexpr bool IsOldHouse(Id id) { return id == OldHouseFirstId || id == OldHouseSecondId; }
	constexpr bool IsHillHome(Id id) { return id == BlueHouseId || (id >= FirstHillHome && id <= LastHillHome) || IsOldHouse(id); }
	constexpr bool IsNeighborHome(Id id) { return (id >= FirstNeighborHome && id <= LastNeighborHome) || IsHillHome(id); }
	constexpr bool IsHillHostMap(Id id) { return IsHillHome(id) || id == HillBarberId || id == HillStationeryId; }
	constexpr bool IsMarket(Id id) { return id == EunhaMarketId || id == HillMarketId; }
	constexpr bool IsArcade(Id id) { return id == ArcadeId || id == HillArcadeId; }
	constexpr bool IsShopInterior(Id id)
	{
		return IsMarket(id) || IsArcade(id) || id == StationeryId || id == BarberId ||
			id == HillStationeryId || id == HillBarberId;
	}
	constexpr bool IsInterior(Id id) { return id == ArcheryGymId || id == HeroHomeId || IsSchool(id) || IsShopInterior(id) || IsNeighborHome(id); }

	// The roof is outside, but belongs to the house for landing, minimap and floor logic.
	constexpr bool IsBuildingMap(Id id) { return IsInterior(id) || id == OldHouseRoofId; }

	// Door animation on both maps. Cross only after the last opening frame.
	constexpr unsigned DoorOpenMs = 330;
	constexpr unsigned DoorCrossMs = DoorOpenMs + 90;
	constexpr unsigned DoorCloseMs = DoorCrossMs + 180;
	constexpr unsigned DoorEndMs = DoorCloseMs + 300;
	constexpr int BedX = 2;
	constexpr int BedY = 8;

	// The editor and pathfinder share a fixed grid. Only the playable rectangle is stored.
	constexpr int Columns(Id id)
	{
		if (id == OldHouseRoofId) return 25;
		if (id == NorthForestId) return NorthForestWidth;
		if (IsShopInterior(id)) return ShopWidth;
		if (id == ArcheryGymId) return ArcheryOfficeWidth;
		return (id == HeroHomeId || IsNeighborHome(id)) ? HomeWidth : IsSchool(id) ? SchoolWidth : Width;
	}
	constexpr int Rows(Id id)
	{
		if (id == OldHouseRoofId) return 19;
		if (id == NorthForestId) return NorthForestHeight;
		if (IsShopInterior(id)) return ShopHeight;
		if (id == ArcheryGymId) return ArcheryOfficeHeight;
		return (id == HeroHomeId || IsNeighborHome(id)) ? HomeHeight : IsSchool(id) ? SchoolHeight : Height;
	}

	// The indoor clerk stands behind two rows of counter furniture.
	constexpr int MerchantOffset(Id id) { return IsMarket(id) ? 3 : 1; }
	constexpr int CounterRadius(Id id) { return IsMarket(id) ? 1 : 0; }
	constexpr bool ValidMerchant(Id id, int x, int y)
	{
		return x >= CounterRadius(id) && x < Columns(id) - CounterRadius(id) &&
			y >= 0 && y < Rows(id) - MerchantOffset(id);
	}

	using Grid = std::array<std::string, Height>;
	using Cells = std::bitset<Width * Height>;

	struct Rect
	{
		int left, top, right, bottom;
		bool Contains(int x, int y) const
		{
			return left <= x && x <= right && top <= y && y <= bottom;
		}
	};

	struct Layer
	{
		std::string kind;
		std::wstring name;
		std::wstring spritePath; // Only the bitmap may be shared. Placements belong to this map.
	};

	// IDs are shared with the dialogue table. Columns 0..6 are town residents in neuti95_cast.
	constexpr unsigned FirstSchoolResident = 19;
	constexpr unsigned SchoolResidentCount = 16;
	constexpr unsigned GicheolId = 9; // Keep his town row for the portrait and dialogue.
	constexpr unsigned ArcadeOwnerId = FirstSchoolResident + SchoolResidentCount;
	constexpr unsigned FirstNeighborResident = ArcadeOwnerId + 1;
	constexpr unsigned NeighborCount = LastNeighborHome - FirstNeighborHome + 1 + 2; // Homes and two shops.
	constexpr unsigned FirstHillResident = FirstNeighborResident + NeighborCount;
	constexpr unsigned HillResidentCount = 16;
	constexpr unsigned FirstHillHost = FirstHillResident + HillResidentCount;
	constexpr unsigned HillHostCount = LastHillHome - FirstHillHome + 1 + 2; // Homes, barber and stationery.
	constexpr unsigned HillArcadeOwnerId = FirstHillHost + HillHostCount;
	constexpr unsigned HillArcadeBoyId = HillArcadeOwnerId + 1;
	constexpr unsigned RepairmanId = HillArcadeBoyId + 1;
	// The two fixed arcade portraits have dialogue IDs but no columns on the walking sheet.
	constexpr int HillHostColumns = int(HillHostCount) + 1;
	constexpr bool IsHillHostId(unsigned id)
	{
		return (id >= FirstHillHost && id < FirstHillHost + HillHostCount) || id == RepairmanId;
	}
	constexpr bool IsArcadeOwner(unsigned id) { return id == ArcadeOwnerId || id == HillArcadeOwnerId; }
	constexpr int ArcadeSeatX = 4, ArcadeSeatY = 5;
	constexpr int ArcadeOwnerX = 14, ArcadeOwnerY = 3;
	constexpr int ArcadeAisleY = 6;
	constexpr int ArcadePrice = 100;
	constexpr int ArcadePrize = 200;
	constexpr int ArcadeGoal = 3;

	// The stool in front of each cabinet marks its only playable cell.
	constexpr bool IsArcadeMachine(Id map, int x, int y)
	{
		if (!IsArcade(map))
			return false;
		if (y == ArcadeAisleY)
			return x >= 2 && x <= 10 && x % 2 == 0 && x != ArcadeSeatX;
		return y == 10 && (x == 3 || x == 5 || x == 13 || x == 15);
	}

	constexpr int FirstSchoolColumn = 7;
	constexpr int TeacherColumns = 5;
	constexpr int SchoolColumns = TeacherColumns + 7;
	constexpr int FirstNeighborColumn = FirstSchoolColumn + SchoolColumns;
	constexpr int FirstHillColumn = FirstNeighborColumn + int(NeighborCount);
	constexpr int FirstHillHostColumn = FirstHillColumn + int(HillResidentCount);
	struct ResidentRoute
	{
		struct Stop { int x, y, pauseMs; };
		unsigned id;
		int column, stepMs;
		std::vector<Stop> stops; // Starts at home. The final leg returns there.
	};

	// Shared sheets can be used in several maps, independent of the active map folder.
	namespace Art
	{
		constexpr auto Town = L"Sprite\\NPC\\Neuti95\\neuti95_cast.bmp";
		constexpr auto Sleepers = L"Sprite\\NPC\\Neuti95\\town_sleepers.bmp";
		constexpr auto Outfits = L"Sprite\\NPC\\Neuti95\\town_outfits.bmp";
		constexpr auto Umbrellas = L"Sprite\\NPC\\Neuti95\\town_umbrellas.bmp";
		constexpr auto Shadows = L"Sprite\\NPC\\Neuti95\\neuti95_shadows.bmp";
		constexpr auto Shop = L"Sprite\\NPC\\Neuti95\\neuti95_shop.bmp";
		constexpr auto School = L"Sprite\\NPC\\School\\school_people.bmp";
		constexpr auto Neighbors = L"Sprite\\NPC\\Neighbors\\neighbors_cast.bmp";
		constexpr auto Hill = L"Sprite\\NPC\\Main01\\main01_cast.bmp";
		constexpr auto HillHosts = L"Sprite\\NPC\\HillVillage\\hill_hosts.bmp";
		constexpr auto HillCashier = L"Sprite\\NPC\\HillVillage\\hill_cashier.bmp";
		constexpr auto HillArcade = L"Sprite\\NPC\\HillVillage\\hill_arcade_people.bmp";
		constexpr auto ArcadeOwner = L"Sprite\\NPC\\Arcade\\arcade_owner.bmp";
		constexpr auto ArcadeBoy = L"Sprite\\NPC\\Arcade\\arcade_boy.bmp";
		inline std::wstring Door(const std::wstring& sheet) { return L"Sprite\\Map\\HeroHome\\" + sheet + L".bmp"; }
	}

	struct MapInfo
	{
		Id id = 0;
		std::wstring name, background, collision;
		std::wstring folder; // Empty for a flat layout, otherwise a validated folder plus '\\'.
		int monsters = 0;
		int merchantX = -1, merchantY = -1;
		std::vector<Layer> layers;
		std::vector<ResidentRoute> residents;
		std::vector<Rect> safeZones, noSpawn;
		Grid grid;
		Cells ice;

		bool IsIce(int x, int y) const
		{
			return unsigned(x) < Width && unsigned(y) < Height && ice[y * Width + x];
		}

		std::wstring SpritePath(const std::wstring& file) const { return L"Sprite\\Map\\" + folder + file; }
		std::wstring CollisionPath() const { return L"Tilemap\\" + folder + collision; }
		std::wstring PlacementFile(const std::wstring& layer) const;

		int MerchantEventY() const { return merchantY + MerchantOffset(id); }
		bool AtCounter(int x, int y) const
		{
			return merchantX >= 0 && y == MerchantEventY() &&
				x >= merchantX - CounterRadius(id) && x <= merchantX + CounterRadius(id);
		}
	};

	// A portal consumes one directional step from the source cell.
	struct Portal
	{
		Id from;
		int x, y;
		char direction;
		Id to;
		int destX, destY;
	};

	constexpr bool IsHomeEntrance(Id outside, Id inside)
	{
		return (outside == HillVillageId && inside == BlueHouseId) ||
			(outside == OldHouseRoofId && inside == HeroHomeId);
	}

	inline bool IsHomeDoor(const Portal& p)
	{
		// Only the indoor threshold is fixed. The outdoor landing follows the edited portals.
		const bool entering = IsHomeEntrance(p.from, p.to) && p.direction == 'U';
		const bool leaving = IsHomeEntrance(p.to, p.from) && p.direction == 'D';
		return (entering || leaving) && (entering ? p.destX : p.x) == HomeWidth / 2 &&
			(entering ? p.destY : p.y) == HomeHeight - 2;
	}

	struct Catalog
	{
		std::vector<MapInfo> maps;
		Id startMap = 0;
		int spawnX = 0, spawnY = 0;
		std::vector<Portal> portals;
	};

	std::wstring ResourceRoot();
	std::filesystem::path NativePath(std::wstring path);
	const Catalog& Data();
	bool HasMap(Id id);
	const MapInfo& Map(Id id);
	void ValidateClientAssets();
	const Portal* FindPortal(Id id, int x, int y, int toX, int toY);
	bool IsPortalCell(Id id, int x, int y);
	bool IsSharedLanding(Id id, int x, int y);

	inline bool IsExit(Id id, int x, int y, int toX, int toY)
	{
		return FindPortal(id, x, y, toX, toY) != nullptr;
	}

	template<typename TilemapType>
	void LoadMap(TilemapType& tiles, Id id)
	{
		const auto& rows = Map(id).grid;
		tiles.SetMapSize({ Width, Height });
		tiles.SetTileSize(CellSize);
		auto& grid = tiles.GetTiles();
		for (int y = 0; y < Height; ++y)
			for (int x = 0; x < Width; ++x)
				grid[y][x].value = rows[y][x] - '0';
	}

	// Destination and source indices are y * Columns(id) + x in the same original background.
	using FloorTiles = std::map<int, int>;
	FloorTiles ReadFloorTiles(Id id);
	void SaveFloorTiles(Id id, const FloorTiles& tiles);

	// Optional visual overrides are keyed by sheet and zero-based placement index.
	using DrawOrderKey = std::pair<std::wstring, unsigned>;
	using DrawOrders = std::map<DrawOrderKey, int>;
	constexpr int MaxDrawOrder = 99;
	DrawOrders ReadDrawOrders(Id id);
	void SaveDrawOrders(Id id, const DrawOrders& orders);

	// Delta from the original anchor in whole cells, preserving fractional anchors and sprite pivots.
	struct PlacementOffset
	{
		int x = 0, y = 0;
		constexpr bool operator==(const PlacementOffset& other) const { return x == other.x && y == other.y; }
		constexpr bool operator!=(const PlacementOffset& other) const { return !(*this == other); }
	};
	using PlacementOffsets = std::map<DrawOrderKey, PlacementOffset>;
	// New objects have stable serials, independent of the source table and its row numbering.
	constexpr unsigned AddedPlacementBase = 0x40000000u;
	struct AddedPlacement
	{
		unsigned source = 0;
		PlacementOffset shift;
		bool operator==(const AddedPlacement& other) const { return source == other.source && shift == other.shift; }
		bool operator!=(const AddedPlacement& other) const { return !(*this == other); }
	};

	struct PlacementLayout
	{
		PlacementOffsets offsets;
		std::set<DrawOrderKey> removed;
		std::map<DrawOrderKey, AddedPlacement> added;
		unsigned nextId = 1;

		bool operator==(const PlacementLayout& other) const
		{
			return nextId == other.nextId && offsets == other.offsets && removed == other.removed && added == other.added;
		}
		bool operator!=(const PlacementLayout& other) const { return !(*this == other); }
	};
	PlacementLayout ReadPlacementLayout(Id id);
	void SavePlacementLayout(Id id, const PlacementLayout& layout);

	// Keep the 64x96 bed and both standing cells to its right inside the room.
	constexpr bool ValidBedOffset(PlacementOffset offset)
	{
		return offset.x >= 1 - BedX && offset.x <= HomeWidth - 3 - BedX &&
			offset.y >= 1 - BedY && offset.y <= HomeHeight - 2 - BedY;
	}

	struct BedPosition { int x, y; };
	PlacementOffset HomeFixtureOffset(const wchar_t* sheet);
	inline PlacementOffset BedOffset()
	{
		static const auto offset = HomeFixtureOffset(L"hero_home_bed");
		return offset;
	}
	inline BedPosition BedCell()
	{
		const auto offset = BedOffset();
		return { BedX + offset.x, BedY + offset.y };
	}

	inline bool IsBedside(Id map, int x, int y)
	{
		if (map != HeroHomeId) return false;
		const auto bed = BedCell();
		return x == bed.x + 2 && (y == bed.y || y == bed.y + 1);
	}

	// Editor operations validate both sides of every link before publishing changes.
	void SaveSettings(Id id, const std::wstring& name, int monsters, int merchantX, int merchantY,
		bool setStart, int spawnX, int spawnY);
	std::vector<Portal> ReadPortals();
	void SavePortals(const std::vector<Portal>& portals);
	void ReloadGrid(Id id);
	void SaveGrid(Id id, const Grid& rows);

	template<typename TilemapType>
	void ReloadMap(TilemapType& tiles, Id id)
	{
		ReloadGrid(id);
		LoadMap(tiles, id);
	}

	template<typename TilemapType>
	void SaveMap(TilemapType& tiles, Id id)
	{
		Grid rows;
		const auto& grid = tiles.GetTiles();
		for (int y = 0; y < Height; ++y)
			for (int x = 0; x < Width; ++x)
				rows[y] += grid.at(y).at(x).value == 0 ? '0' : '1';
		SaveGrid(id, rows);
	}
}
