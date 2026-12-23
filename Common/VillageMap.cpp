#include "VillageMap.h"
#include "Aquarium.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#else
#include <codecvt>
#include <locale>
#endif

namespace VillageMap
{
	std::filesystem::path NativePath(std::wstring path)
	{
#ifdef _WIN32
		return path;
#else
		std::replace(path.begin(), path.end(), L'\\', L'/');
		return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.to_bytes(path);
#endif
	}

	namespace
	{
#ifdef _WIN32
		std::wstring LocateResources()
		{
			wchar_t module[32768];
			const auto length = ::GetModuleFileNameW(nullptr, module, _countof(module));
			if (length == 0 || length >= _countof(module))
				throw std::runtime_error("Cannot locate the game executable");

			std::wstring dir(module, length);
			for (auto sep = dir.rfind(L'\\'); sep != std::wstring::npos; sep = dir.rfind(L'\\'))
			{
				dir.resize(sep);
				const auto root = dir + L"\\Resources";
				const auto flags = ::GetFileAttributesW(root.c_str());
				if (flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY))
					return root + L"\\";
			}
			throw std::runtime_error("Cannot locate Resources/Data/Maps.txt");
		}

		std::wstring Wide(const std::string& utf8)
		{
			const int len = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(), -1, nullptr, 0);
			if (len < 2 || utf8.find('\0') != std::string::npos)
				throw std::runtime_error("Expected a nonempty UTF-8 value");
			std::wstring value(len, 0);
			::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(), -1, &value[0], len);
			value.pop_back();
			return value;
		}

#else
		std::wstring Wide(const std::string& utf8)
		{
			if (utf8.empty() || utf8.find('\0') != std::string::npos)
				throw std::runtime_error("Expected a nonempty UTF-8 value");
			return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.from_bytes(utf8);
		}

		std::wstring LocateResources()
		{
			namespace fs = std::filesystem;
			if (const auto root = std::getenv("BEAK_RESOURCES"))
				return Wide(root) + L"/";
			auto dir = fs::canonical("/proc/self/exe").parent_path();
			while (dir != dir.root_path())
			{
				if (fs::is_regular_file(dir / "Resources/Data/Maps.txt"))
					return Wide(dir.string()) + L"/Resources/";
				dir = dir.parent_path();
			}
			throw std::runtime_error("Cannot locate Resources/Data/Maps.txt");
		}
#endif

		std::wstring FileName(const std::string& field, const char* suffix)
		{
			if (field.empty() || field.find_first_of("\\/:*?\"<>|") != std::string::npos || field[0] == '.' ||
				field.back() == ' ' || field.back() == '.' || field.size() < std::strlen(suffix) ||
				field.compare(field.size() - std::strlen(suffix), std::strlen(suffix), suffix) != 0)
				throw std::runtime_error("Invalid file name or extension: " + field);
			return Wide(field);
		}

		std::wstring OptionalFolder(std::istringstream& row, const std::wstring& fallback)
		{
			if (!row.eof()) row >> std::ws;
			if (row.eof() || row.peek() == '#') return fallback;
			std::string folder;
			row >> folder;
			return FileName(folder, "") + L"\\";
		}

		bool Inside(int x, int y)
		{
			return x >= 0 && x < Width && y >= 0 && y < Height;
		}

		std::string ReadText(const std::string& file, bool optional = false)
		{
			const auto path = ResourceRoot() + L"Data\\" + Wide(file);
			const auto native = NativePath(path);
			if (optional && !std::filesystem::exists(native)) return {};
			std::ifstream input(native, std::ios::binary);
			if (!input)
				throw std::runtime_error("Cannot open Resources/Data/" + file);
			std::ostringstream contents;
			contents << input.rdbuf();
			if (input.bad())
				throw std::runtime_error("Read error in " + file);
			return contents.str();
		}

		// The exact bytes parsed at startup also serve as our external-edit check.
		std::string& MapsText()
		{
			static std::string text = ReadText("Maps.txt");
			return text;
		}

		template<class Parse>
		void ReadLines(const std::string& file, const std::string& text, Parse parse)
		{
			std::istringstream input(text);
			std::string line;
			int number = 0;
			while (std::getline(input, line))
			{
				if (++number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
					line.erase(0, 3);
				std::istringstream row(line);
				row >> std::ws;
				if (row.eof() || row.peek() == '#')
					continue;
				try
				{
					parse(row);
					if (row.fail())
						throw std::runtime_error("Missing or invalid value");
					row >> std::ws;
					if (!row.eof() && row.peek() != '#')
						throw std::runtime_error("Unexpected extra field");
				}
				catch (const std::runtime_error& error)
				{
					throw std::runtime_error(file + " line " + std::to_string(number) + ": " + error.what());
				}
			}
			if (input.bad())
				throw std::runtime_error("Read error in " + file);
		}

		MapInfo& Lookup(Catalog& data, Id id)
		{
			for (auto& map : data.maps)
				if (map.id == id)
					return map;
			throw std::runtime_error("Unknown map ID " + std::to_string(id));
		}

		void CheckGrid(const Grid& rows, Id id)
		{
			for (int y = 0; y < Height; ++y)
				if (rows[y].size() != Width || rows[y].find_first_not_of("01") != std::string::npos ||
					rows[y].find('0', y < Rows(id) ? Columns(id) : 0) != std::string::npos)
					throw std::runtime_error("Invalid row " + std::to_string(y + 1) + " for map " + std::to_string(id));
		}

		Grid ReadGrid(const MapInfo& map)
		{
			std::ifstream input(NativePath(ResourceRoot() + map.CollisionPath()));
			int width, height;
			if (!(input >> width >> height) || width != Columns(map.id) || height != Rows(map.id))
				throw std::runtime_error("Unexpected collision dimensions for map " + std::to_string(map.id));
			Grid rows;
			for (int y = 0; y < Height; ++y)
			{
				if (y < height && (!(input >> rows[y]) || rows[y].size() != width))
					throw std::runtime_error("Invalid collision row for map " + std::to_string(map.id));
				rows[y].resize(Width, '1');
			}
			CheckGrid(rows, map.id);
			std::string extra;
			if (input >> extra || input.bad())
				throw std::runtime_error("Unexpected collision data for map " + std::to_string(map.id));
			return rows;
		}

		// Authored separately from the year-round grid. Collision never depends
		// on the client's water palette, shadows or a particular camera view.
		void ReadIce(MapInfo& map)
		{
			const auto file = "Ice\\" + std::to_string(map.id) + ".txt";
			std::bitset<Height> seen;
			ReadLines(file, ReadText(file, true), [&](std::istringstream& row)
			{
				int y;
				std::string cells;
				if (!(row >> y >> cells) || IsBuildingMap(map.id) || y <= 0 || y >= Rows(map.id) - 1 ||
					seen[y] || cells.size() != Columns(map.id) || cells.find_first_not_of(".+") != std::string::npos ||
					cells.front() != '.' || cells.back() != '.')
					throw std::runtime_error("Invalid winter water row");
				seen.set(y);
				for (int x = 0; x < Columns(map.id); ++x)
					if (cells[x] == '+') map.ice.set(y * Width + x);
			});
		}

		void ReadMaps(Catalog& data, const std::string& text)
		{
			ReadLines("Maps.txt", text, [&](std::istringstream& row)
			{
				std::string key;
				row >> key;
				if (key == "start")
				{
					int id;
					if (data.startMap || !(row >> id >> data.spawnX >> data.spawnY) || id <= 0)
						throw std::runtime_error("Expected one start mapID x y");
					data.startMap = id;
					return;
				}
				if (key == "map")
				{
					MapInfo map;
					std::string name, background, collision;
					int id;
					if (!(row >> id >> std::quoted(name) >> background >> collision >> map.monsters) ||
						id <= 0 || map.monsters < 0 || map.monsters > 100)
						throw std::runtime_error("Expected map ID name background.bmp collision.txt monsters (0..100)");
					map.id = id;
					map.name = Wide(name);
					map.background = FileName(background, ".bmp");
					map.collision = FileName(collision, ".txt");
					// The optional last field groups all three resource types by location.
					map.folder = OptionalFolder(row, L"");
					for (const auto& previous : data.maps)
					{
						if (map.id == previous.id)
							throw std::runtime_error("Duplicate map ID " + std::to_string(id));

#ifdef _WIN32
						if (::_wcsicmp(map.CollisionPath().c_str(), previous.CollisionPath().c_str()) == 0)
#else
						if (::wcscasecmp(map.CollisionPath().c_str(), previous.CollisionPath().c_str()) == 0)
#endif
							throw std::runtime_error("Each map must have its own collision file");
					}
					map.grid = ReadGrid(map);
					ReadIce(map);
					data.maps.push_back(std::move(map));
					return;
				}
				if (data.maps.empty())
					throw std::runtime_error("Expected a map before its settings");
				auto& map = data.maps.back();
				if (key == "merchant")
				{
					if (map.merchantX >= 0 || !(row >> map.merchantX >> map.merchantY) ||
						!ValidMerchant(map.id, map.merchantX, map.merchantY))
						throw std::runtime_error("Expected one merchant x y with room for an event below");
				}
				else if (key == "resident")
				{
					ResidentRoute r{};
					int x, y, endX, endY, pauseMs;
					const bool school = IsSchool(map.id);
					const bool hill = IsHillHostMap(map.id);
					const bool neighbor = hill || IsNeighborHome(map.id) || map.id == StationeryId || map.id == BarberId;
					const auto firstId = school ? FirstSchoolResident : FirstNeighborResident;
					const auto endId = firstId + (school ? SchoolResidentCount : NeighborCount);
					const auto firstColumn = hill ? FirstHillHostColumn : school ? FirstSchoolColumn : FirstNeighborColumn;
					if ((!school && !neighbor) || !(row >> r.id >> r.column >> x >> y >> endX >> endY >> r.stepMs >> pauseMs) ||
						(hill ? !IsHillHostId(r.id) : (r.id < firstId || r.id >= endId)) ||
						r.column < firstColumn || r.column >= firstColumn + (hill ? HillHostColumns : school ? SchoolColumns : int(NeighborCount)) ||
						r.stepMs <= 0 || pauseMs < 0)
						throw std::runtime_error("Invalid indoor resident ID, sprite, route or timing");
					if (school && x == endX && y == endY)
						throw std::runtime_error("School residents must walk");
					r.stops = { {x, y, pauseMs}, {endX, endY, pauseMs / 2} };
					map.residents.push_back(std::move(r));
				}
				else if (key == "patrol")
				{
					ResidentRoute r{};
					if (map.id != HillVillageId || !(row >> r.id >> r.column >> r.stepMs) ||
						r.id < FirstHillResident || r.id >= FirstHillResident + HillResidentCount ||
						r.column < FirstHillColumn || r.column >= FirstHillColumn + int(HillResidentCount) ||
						r.stepMs <= 0)
						throw std::runtime_error("Invalid hill resident ID, sprite or step duration");
					while (!row.eof())
					{
						row >> std::ws;
						if (row.eof() || row.peek() == '#') break;
						ResidentRoute::Stop stop{};
						if (!(row >> stop.x >> stop.y >> stop.pauseMs) || stop.pauseMs < 0)
							throw std::runtime_error("Expected patrol stop x y pauseMs");
						r.stops.push_back(stop);
					}
					if (r.stops.size() < 2)
						throw std::runtime_error("Patrol needs at least two stops");
					map.residents.push_back(std::move(r));
				}
				else if (key == "layer")
				{
					std::string kind, name;
					if (!(row >> kind >> name) || (kind != "atlas" && kind != "foreground" && kind != "lanterns"))
						throw std::runtime_error("Expected layer atlas/foreground/lanterns fileStem");
					const auto sheet = FileName(name, "");
					const auto folder = kind == "atlas" ? OptionalFolder(row, map.folder) : map.folder;
					map.layers.push_back({ kind, sheet, L"Sprite\\Map\\" + folder + sheet + L".bmp" });
				}
				else if (key == "safe" || key == "no_spawn")
				{
					Rect r;
					if (!(row >> r.left >> r.top >> r.right >> r.bottom) ||
						!Inside(r.left, r.top) || !Inside(r.right, r.bottom) || r.left > r.right || r.top > r.bottom)
						throw std::runtime_error("Expected a valid rectangle: left top right bottom");
					(key == "safe" ? map.safeZones : map.noSpawn).push_back(r);
				}
				else
					throw std::runtime_error("Unknown map setting: " + key);
			});
			if (data.maps.empty() || !data.startMap)
				throw std::runtime_error("Maps.txt needs maps and one start position");
		}

		std::vector<Portal> ParsePortals()
		{
			std::vector<Portal> portals;
			ReadLines("Portals.txt", ReadText("Portals.txt"), [&](std::istringstream& row)
			{
				Portal p{};
				std::string direction;
				if (!(row >> p.from >> p.x >> p.y >> direction >> p.to >> p.destX >> p.destY) || direction.size() != 1)
					throw std::runtime_error("Expected fromMap x y direction toMap destX destY");
				p.direction = direction[0];
				portals.push_back(p);
			});
			return portals;
		}

		void Validate(Catalog& data)
		{
			auto check = [&](Id id, int x, int y, const std::string& label)
			{
				const auto& map = Lookup(data, id);
				if (!Inside(x, y) || map.grid[y][x] != '0' || (map.merchantX == x && map.merchantY == y))
					throw std::runtime_error(label + " blocked or outside map " + std::to_string(id) +
						" (" + std::to_string(x) + "," + std::to_string(y) + ")");
			};
			check(data.startMap, data.spawnX, data.spawnY, "Spawn");
			for (const auto& map : data.maps)
			{
				// The seated boy and the operator are fixed sprites on blocked scenery.
				if (IsArcade(map.id))
				{
					if (map.grid[ArcadeSeatY][ArcadeSeatX] != '1' || map.grid[ArcadeOwnerY][ArcadeOwnerX] != '1')
						throw std::runtime_error("Arcade seat and booth must be blocked");
					check(map.id, ArcadeSeatX, ArcadeAisleY, "Arcade seat access");
					for (int x = ArcadeOwnerX - 1; x <= ArcadeOwnerX + 1; ++x)
						check(map.id, x, ArcadeAisleY, "Arcade counter access");
				}
				if (map.merchantX < 0)
					continue;
				// The shopkeeper is drawn over a blocked cupboard tile, outside the customer area.
				if (!IsMarket(map.id) && map.grid[map.merchantY][map.merchantX] != '0')
					throw std::runtime_error("Invalid merchant location");
				const int radius = CounterRadius(map.id);
				for (int x = map.merchantX - radius; x <= map.merchantX + radius; ++x)
					check(map.id, x, map.MerchantEventY(), "Merchant event");
			}

			std::set<unsigned> residentIds;
			std::map<std::tuple<Id, int, int>, unsigned> routes;
			for (const auto& map : data.maps)
			{
				for (const auto& r : map.residents)
				{
					if (!residentIds.insert(r.id).second)
						throw std::runtime_error("Duplicate resident ID " + std::to_string(r.id));
					// Validate every tile including the closing leg. One walker may
					// retrace a stretch, but two different routes must never overlap.
					int x = r.stops.back().x, y = r.stops.back().y;
					for (const auto& stop : r.stops)
					{
						if ((x != stop.x && y != stop.y) ||
							(map.id == HillVillageId && x == stop.x && y == stop.y))
							throw std::runtime_error("Invalid route segment for resident " + std::to_string(r.id));
						for (;;)
						{
							check(map.id, x, y, "Resident " + std::to_string(r.id));
							const auto owner = routes.emplace(std::make_tuple(map.id, x, y), r.id);
							const bool safe = map.id != HillVillageId || std::any_of(map.safeZones.begin(),
								map.safeZones.end(), [=](const Rect& area) { return area.Contains(x, y); });
							if (owner.first->second != r.id || !safe || map.AtCounter(x, y) ||
								(map.id == data.startMap && x == data.spawnX && y == data.spawnY))
								throw std::runtime_error("Conflict on resident route " + std::to_string(r.id) +
									" at (" + std::to_string(x) + "," + std::to_string(y) + ")");
							if (x == stop.x && y == stop.y) break;
							x += (x < stop.x) - (x > stop.x);
							y += (y < stop.y) - (y > stop.y);
						}
					}
				}
			}

			std::set<std::tuple<Id, int, int, char>> used;
			for (const auto& p : data.portals)
			{
				check(p.from, p.x, p.y, "Portal source");
				check(p.to, p.destX, p.destY, "Portal destination");
				if (routes.count({ p.from, p.x, p.y }) || routes.count({ p.to, p.destX, p.destY }))
					throw std::runtime_error("A resident route crosses a portal");
				if (p.direction != 'L' && p.direction != 'R' && p.direction != 'U' && p.direction != 'D')
					throw std::runtime_error("Portals.txt direction must be L, R, U or D");
				if (p.from == p.to && p.x == p.destX && p.y == p.destY)
					throw std::runtime_error("Portal destination equals its source");
				if (!used.emplace(p.from, p.x, p.y, p.direction).second)
					throw std::runtime_error("Duplicate portal on map " + std::to_string(p.from) +
						" (" + std::to_string(p.x) + "," + std::to_string(p.y) + ") " + p.direction);
			}
		}

#ifdef _WIN32
		std::string EncodeName(const std::wstring& name)
		{
			bool visible = false;
			for (wchar_t ch : name)
			{
				WORD type = 0;
				if (!ch || !::GetStringTypeW(CT_CTYPE1, &ch, 1, &type) || (type & C1_CNTRL) || ch == 0x2028 || ch == 0x2029)
					throw std::runtime_error("Invalid map name");
				if (!(type & C1_SPACE) && ch != 0x200B && ch != 0xFEFF)
					visible = true;
			}
			const int n = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.c_str(), -1, nullptr, 0, nullptr, nullptr);
			if (!visible || n < 2)
				throw std::runtime_error("Invalid map name");
			std::string bytes(n, 0);
			::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.c_str(), -1, &bytes[0], n, nullptr, nullptr);
			bytes.pop_back();
			return bytes;
		}

		// Patch just the changed fields. Leave comments, BOM, layer order and line endings intact.
		std::string EditMapsText(const MapInfo& map, const std::wstring& name, int monsters,
			int merchantX, int merchantY, bool setStart, int spawnX, int spawnY)
		{
			std::ostringstream quoted;
			quoted << std::quoted(EncodeName(name));
			const auto quotedName = quoted.str();
			const auto& text = MapsText();
			const size_t bom = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
			std::string result = text.substr(0, bom);
			std::istringstream input(text.substr(bom));
			const std::string merchant = "merchant " + std::to_string(merchantX) + " " + std::to_string(merchantY);
			bool active = false;
			std::string line;
			while (std::getline(input, line))
			{
				if (!input.eof())
					line += '\n';
				std::istringstream row(line);
				auto pos = [&]() -> size_t { return row.eof() ? line.size() : static_cast<size_t>(row.tellg()); };
				std::string key;
				row >> std::ws;
				const size_t begin = pos();
				row >> key;
				if (key == "map")
				{
					Id id;
					row >> id >> std::ws;
					active = id == map.id;
					if (active)
					{
						std::string value, background, collision;
						const auto nameStart = pos();
						row >> std::quoted(value);
						const auto nameEnd = pos();
						row >> background >> collision >> std::ws;
						const auto countStart = pos();
						int count;
						row >> count;
						if (count != monsters)
							line.replace(countStart, pos() - countStart, std::to_string(monsters));
						if (map.name != name)
							line.replace(nameStart, nameEnd - nameStart, quotedName);
						if (merchantX >= 0 && map.merchantX < 0)
						{
							const std::string eol = line.find("\r\n") != std::string::npos ? "\r\n" : "\n";
							if (input.eof()) line += eol;
							line += merchant;
							if (!input.eof()) line += eol;
						}
					}
				}
				else if (key == "merchant" && active)
				{
					int x, y;
					row >> x >> y;
					if (merchantX < 0 && line.find('#') == std::string::npos)
						continue;
					if (x != merchantX || y != merchantY)
						line.replace(begin, pos() - begin, merchantX < 0 ? "" : merchant);
				}
				else if (key == "start" && setStart)
				{
					Id id;
					int x, y;
					row >> id >> x >> y;
					if (id != map.id || x != spawnX || y != spawnY)
						line.replace(begin, pos() - begin, "start " + std::to_string(map.id) + " " +
							std::to_string(spawnX) + " " + std::to_string(spawnY));
				}
				result += line;
			}
			return result;
		}

#endif
		void CheckSpawnCapacity(const Catalog& data, const MapInfo& map)
		{
			int remaining = map.monsters;
			if (remaining == 0)
				return;
			auto blocked = map.grid;
			if (data.startMap == map.id)
				blocked[data.spawnY][data.spawnX] = '1';
			if (map.merchantX >= 0)
			{
				blocked[map.merchantY][map.merchantX] = '1';
				const int radius = CounterRadius(map.id);
				for (int x = map.merchantX - radius; x <= map.merchantX + radius; ++x)
					blocked[map.MerchantEventY()][x] = '1';
			}
			for (const auto& p : data.portals)
			{
				if (p.from == map.id) blocked[p.y][p.x] = '1';
				if (p.to == map.id) blocked[p.destY][p.destX] = '1';
			}
			auto exclude = [&](const std::vector<Rect>& zones)
			{
				for (const auto& zone : zones)
					for (int y = zone.top; y <= zone.bottom; ++y)
						std::fill(blocked[y].begin() + zone.left, blocked[y].begin() + zone.right + 1, '1');
			};
			exclude(map.safeZones);
			exclude(map.noSpawn);
			for (const auto& row : blocked)
			{
				remaining -= static_cast<int>(std::count(row.begin(), row.end(), '0'));
				if (remaining <= 0)
					return;
			}
			throw std::runtime_error("Not enough monster spawn cells on map " + std::to_string(map.id));
		}

#ifdef BEAK_SERVER
		// 원본에만 있는 통로는 유지한다. 상대 맵과 방향이 같은 출입구는 파일 순서대로 대응시킨다.
		void ApplyUnityMaps(Catalog& data)
		{
			for (auto& m : data.maps)
			{
				auto path = ResourceRoot() + L"Data\\UnityMaps\\" + std::to_wstring(m.id) + L".txt";
				std::ifstream in(NativePath(path));
				if (!in) continue;
				std::string tag;
				int id, w, h;
				if (!(in >> tag >> id >> w >> h) || tag != "BEAK1" || id != m.id || w != Columns(id) || h != Rows(id))
					throw std::runtime_error("Invalid Unity map header");
				for (int y = 0; y < h; ++y)
				{
					if (!(in >> m.grid[y]) || int(m.grid[y].size()) != w) throw std::runtime_error("Invalid Unity map row");
					m.grid[y].resize(Width, '1');
				}
				CheckGrid(m.grid, id);
				std::set<size_t> changed;
				while (in >> std::ws && !in.eof())
				{
					Portal p{};
					p.from = id;
					if (!(in >> p.x >> p.y >> p.direction >> p.to >> p.destX >> p.destY) ||
						!strchr("UDLR", p.direction) || p.x < 0 || p.x >= w || p.y < 0 || p.y >= h ||
						!Inside(p.destX, p.destY) || changed.size() >= 256)
						throw std::runtime_error("Invalid Unity portal");
					size_t i = 0;
					for (; i < data.portals.size(); ++i)
					{
						auto& old = data.portals[i];
						if (!changed.count(i) && old.from == id && old.to == p.to && old.direction == p.direction) break;
					}
					if (i == data.portals.size()) data.portals.push_back(p);
					else data.portals[i] = p;
					changed.insert(i);
				}
			}
		}
#endif

		Catalog& Storage()
		{
			static Catalog data = []
			{
				Catalog result;
				ReadMaps(result, MapsText());
				result.portals = ParsePortals();
				Validate(result);
#ifdef BEAK_SERVER
				try
				{
					auto edited = result;
					ApplyUnityMaps(edited);
					Validate(edited);
					result = std::move(edited);
				}
				catch (const std::exception& e)
				{
					fprintf(stderr, "UnityMaps ignored: %s\n", e.what());
				}
#endif
				return result;
			}();
			return data;
		}

#ifdef _WIN32
		// A failed write must leave the last playable file intact.
		void ReplaceFileContents(const std::wstring& path, const std::string& text, bool binary = false)
		{
			const auto folder = path.substr(0, path.find_last_of(L'\\'));
			wchar_t temp[MAX_PATH];
			if (!::GetTempFileNameW(folder.c_str(), L"map", 0, temp))
				throw std::runtime_error("Cannot create a temporary map file");
			try
			{
				std::ofstream stream(temp, binary ? std::ios::binary : std::ios::out);
				stream << text;
				stream.close();
				if (!stream || !::MoveFileExW(temp, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
					throw std::runtime_error("Save failed. Check folder access and the file's read-only flag.");
			}
			catch (...)
			{
				::DeleteFileW(temp);
				throw;
			}
		}

#endif
		DrawOrderKey ReadPlacementKey(std::istringstream& row)
		{
			std::string sheet;
			unsigned index;
			row >> sheet >> std::ws;
			if (row.peek() == '-' || !(row >> index) || !std::isspace(row.peek()))
				throw std::runtime_error("Expected sheet and zero-based placement index");
			return { FileName(sheet, ""), index };
		}

#ifdef _WIN32
		void WritePlacementKey(std::ostream& file, const DrawOrderKey& key)
		{
			const auto sheet = EncodeName(key.first);
			FileName(sheet, "");
			if (sheet.front() == '#' || sheet.find(' ') != std::string::npos)
				throw std::runtime_error("Invalid placement sheet name");
			file << sheet << ' ' << key.second;
		}

		void SaveMapOverrides(Id id, const std::string& name, const std::string& text)
		{
			const auto folder = ResourceRoot() + L"Data\\" + Wide(name);
			if (!::CreateDirectoryW(folder.c_str(), nullptr) && ::GetLastError() != ERROR_ALREADY_EXISTS)
				throw std::runtime_error("Cannot create Resources/Data/" + name);
			ReplaceFileContents(folder + L"\\" + std::to_wstring(id) + L".txt", text);
		}

#endif
		void CheckPlacementOffset(Id id, const DrawOrderKey& key, PlacementOffset offset)
		{
			if (id == HeroHomeId && key.first == L"hero_home_bed" && key.second == 0 && !ValidBedOffset(offset))
				throw std::runtime_error("Bed or bedside cells outside the room");
			if (id == HeroHomeId && key.first == L"hill_aquarium" && key.second == 0 &&
				(offset.x < -Aquarium::Left || offset.x >= HomeWidth - Aquarium::Right ||
				 offset.y < 1 - Aquarium::Row || offset.y >= HomeHeight - Aquarium::Row))
				throw std::runtime_error("Aquarium outside the room");
			// Border trees can be anchored beyond the playable rectangle.
			if (offset.x < -2 * Width || offset.x > 2 * Width || offset.y < -2 * Height || offset.y > 2 * Height)
				throw std::runtime_error("Placement offset exceeds map limits");
		}

		// A template row is still usable after the corresponding original is hidden.
		void CheckPlacementLayout(Id id, const PlacementLayout& layout)
		{
			if (!layout.nextId || layout.nextId > AddedPlacementBase)
				throw std::runtime_error("Invalid next placement ID");
			std::set<unsigned> serials;
			std::map<std::wstring, unsigned> required;
			auto requireOriginal = [&](const std::wstring& sheet, unsigned index)
			{
				if (index >= AddedPlacementBase || sheet == L"neuti95_people" ||
					(id == HeroHomeId && (sheet == L"hero_home_bed" || sheet == L"hill_aquarium")))
					throw std::runtime_error("Invalid or protected placement");
				auto& count = required[sheet];
				count = (std::max)(count, index + 1);
			};
			for (const auto& key : layout.removed)
				requireOriginal(key.first, key.second);
			for (const auto& entry : layout.added)
			{
				const auto& key = entry.first;
				if (key.second <= AddedPlacementBase || key.second - AddedPlacementBase >= layout.nextId ||
					!serials.insert(key.second).second)
					throw std::runtime_error("Invalid or duplicate added placement ID");
				requireOriginal(key.first, entry.second.source);
				CheckPlacementOffset(id, key, entry.second.shift);
			}
			for (const auto& entry : layout.offsets)
			{
				CheckPlacementOffset(id, entry.first, entry.second);
				if (entry.first.second >= AddedPlacementBase && !layout.added.count(entry.first))
					throw std::runtime_error("Missing added placement for offset");
			}

			// Check each referenced source table once, not once per copy.
			for (const auto& table : required)
			{
				const auto& map = Map(id);
				const auto layer = std::find_if(map.layers.begin(), map.layers.end(), [&](const Layer& item) {
					return item.name == table.first && item.kind != "foreground";
				});
				if (layer == map.layers.end()) throw std::runtime_error("Unknown placement sheet");
				std::ifstream input(NativePath(map.PlacementFile(table.first)));
				std::string line;
				for (unsigned i = 0; i < table.second; ++i)
					if (!std::getline(input >> std::ws, line))
						throw std::runtime_error("Missing original placement row");
			}
		}
	}

	std::wstring ResourceRoot()
	{
		static const auto root = LocateResources();
		return root;
	}

	std::wstring MapInfo::PlacementFile(const std::wstring& layer) const
	{
		return ResourceRoot() + L"Data\\Placements\\" + folder + layer + L".txt";
	}

	const Catalog& Data() { return Storage(); }

	bool HasMap(Id id)
	{
		for (const auto& map : Data().maps)
			if (map.id == id)
				return true;
		return false;
	}

	const MapInfo& Map(Id id) { return Lookup(Storage(), id); }

#ifdef _WIN32
	void ValidateClientAssets()
	{
		const auto root = ResourceRoot();
		for (const auto& map : Data().maps)
		{
			auto bitmap = [&](const std::wstring& file, bool fullSize)
			{
				std::ifstream input((root + file).c_str(), std::ios::binary);
				BITMAPFILEHEADER header{};
				BITMAPINFOHEADER info{};
				input.read(reinterpret_cast<char*>(&header), sizeof(header));
				input.read(reinterpret_cast<char*>(&info), sizeof(info));
				if (!input || header.bfType != 0x4d42 || (fullSize && (info.biWidth != Columns(map.id) * CellSize ||
					(info.biHeight != Rows(map.id) * CellSize && info.biHeight != -Rows(map.id) * CellSize))))
					throw std::runtime_error("Missing or invalid map bitmap for map " + std::to_string(map.id));
			};
			bitmap(map.SpritePath(map.background), true);
			if (map.id == Neuti95Id || !map.residents.empty())
				bitmap(Art::Shadows, false);
			if (!map.residents.empty())
				bitmap(map.id == HillVillageId ? Art::Hill : IsHillHostMap(map.id) ? Art::HillHosts :
					IsSchool(map.id) ? Art::School : Art::Neighbors, false);
			if (map.merchantX >= 0)
				bitmap(map.id == HillMarketId ? Art::HillCashier : Art::Shop, false);
			if (map.id == HillArcadeId)
				bitmap(Art::HillArcade, false);
			else if (map.id == ArcadeId)
			{
				bitmap(Art::ArcadeOwner, false);
				bitmap(Art::ArcadeBoy, false);
				bitmap(Art::Town, false);
			}
			if (map.id == Neuti95Id)
				bitmap(Art::Town, false);
			if (IsNeighborHome(map.id))
				bitmap(Art::Sleepers, false);
			if (HasYardGate(map.id) || IsNeighborHome(map.id) || map.id == OldHouseRoofId || map.id == HeroHomeId)
				bitmap(Art::Outfits, false);
			if (map.id == HillVillageId)
				bitmap(Art::Door(L"hero_door_outer"), false);
			if (map.id == OldHouseRoofId)
				bitmap(Art::Door(L"roof_door_outer"), false);
			if (HasYardGate(map.id))
			{
				bitmap(Art::Door(L"hero_gate"), false);
				bitmap(Art::Umbrellas, false);
			}
			if (map.id == BlueHouseId)
				bitmap(map.SpritePath(L"hero_home_door_base_a.bmp"), true);
			if (map.id == BlueHouseId || map.id == HeroHomeId)
				bitmap(Art::Door(L"hero_door_inner"), false);
			for (const auto& layer : map.layers)
			{
				bitmap(layer.spritePath, layer.kind == "foreground");
				if (layer.kind != "foreground" && !std::ifstream(map.PlacementFile(layer.name).c_str()))
					throw std::runtime_error("Missing object placements for map " + std::to_string(map.id));
			}
		}
	}
#endif

	const Portal* FindPortal(Id id, int x, int y, int toX, int toY)
	{
		// Compare absolute coordinates so a malformed network destination cannot overflow a subtraction.
		char direction = 0;
		if (toY == y && toX == x - 1) direction = 'L';
		if (toY == y && toX == x + 1) direction = 'R';
		if (toX == x && toY == y - 1) direction = 'U';
		if (toX == x && toY == y + 1) direction = 'D';
		if (!direction)
			return nullptr;
		for (const auto& p : Data().portals)
			if (p.from == id && p.x == x && p.y == y && p.direction == direction)
				return &p;
		return nullptr;
	}

	bool IsPortalCell(Id id, int x, int y)
	{
		for (const auto& p : Data().portals)
			if ((p.from == id && p.x == x && p.y == y) || (p.to == id && p.destX == x && p.destY == y))
				return true;
		return false;
	}

	// Players may share the landing of an interior entrance or staircase.
	bool IsSharedLanding(Id id, int x, int y)
	{
		for (const auto& p : Data().portals)
			if (p.to == id && p.destX == x && p.destY == y && (IsBuildingMap(p.from) || IsBuildingMap(p.to)))
				return true;
		return false;
	}

#ifdef _WIN32
	void SaveSettings(Id id, const std::wstring& name, int monsters, int merchantX, int merchantY,
		bool setStart, int spawnX, int spawnY)
	{
		auto& data = Storage();
		auto& current = Lookup(data, id);
		if (monsters < 0 || monsters > 100)
			throw std::runtime_error("Invalid monster count");
		if ((merchantX != -1 || merchantY != -1) && !ValidMerchant(id, merchantX, merchantY))
			throw std::runtime_error("Invalid merchant location");

		// Parse the proposed bytes against the same files a fresh game will read.
		auto text = EditMapsText(current, name, monsters, merchantX, merchantY, setStart, spawnX, spawnY);
		Catalog pending;
		ReadMaps(pending, text);
		pending.portals = ParsePortals();
		Validate(pending);
		auto& map = Lookup(pending, id);
		CheckSpawnCapacity(pending, map);
		if (ReadText("Maps.txt") != MapsText())
			throw std::runtime_error("Maps.txt changed outside the editor. Restart before saving.");
		if (text == MapsText())
			return;
		ReplaceFileContents(ResourceRoot() + L"Data\\Maps.txt", text, true);
		MapsText().swap(text);
		current.name.swap(map.name);
		current.monsters = map.monsters;
		current.merchantX = map.merchantX;
		current.merchantY = map.merchantY;
		data.startMap = pending.startMap;
		data.spawnX = pending.spawnX;
		data.spawnY = pending.spawnY;
	}

#endif
	FloorTiles ReadFloorTiles(Id id)
	{
		const auto file = "FloorTiles\\" + std::to_string(id) + ".txt";
		const int width = Columns(id), height = Rows(id);
		FloorTiles tiles;
		ReadLines(file, ReadText(file, true), [&](std::istringstream& row)
		{
			int x, y, sx, sy;
			if (!(row >> x) || !std::isspace(row.peek()) || !(row >> y) || !std::isspace(row.peek()) ||
				!(row >> sx) || !std::isspace(row.peek()) || !(row >> sy))
				throw std::runtime_error("Expected x y sourceX sourceY");
			if (x < 0 || x >= width || y < 0 || y >= height || sx < 0 || sx >= width || sy < 0 || sy >= height)
				throw std::runtime_error("Floor tile outside map bounds");
			if (!tiles.emplace(y * width + x, sy * width + sx).second)
				throw std::runtime_error("Duplicate floor tile destination");
		});
		// Check duplicate destinations before dropping unchanged cells.
		for (auto it = tiles.begin(); it != tiles.end(); )
			if (it->first == it->second) it = tiles.erase(it);
			else ++it;
		return tiles;
	}

#ifdef _WIN32
	void SaveFloorTiles(Id id, const FloorTiles& tiles)
	{
		const int width = Columns(id), count = width * Rows(id);
		std::ostringstream file;
		file << "# x y sourceX sourceY (zero-based cells in the original background)\n";
		for (const auto& entry : tiles)
		{
			const int dest = entry.first, source = entry.second;
			if (dest < 0 || dest >= count || source < 0 || source >= count)
				throw std::runtime_error("Floor tile outside map bounds");
			if (dest == source) continue;
			file << dest % width << ' ' << dest / width << ' ' << source % width << ' ' << source / width << '\n';
		}
		SaveMapOverrides(id, "FloorTiles", file.str());
	}

#endif
	DrawOrders ReadDrawOrders(Id id)
	{
		const auto file = "DrawOrder\\" + std::to_string(id) + ".txt";
		DrawOrders orders;
		ReadLines(file, ReadText(file, true), [&](std::istringstream& row)
		{
			const auto key = ReadPlacementKey(row);
			int order;
			if (!(row >> order) || order < -MaxDrawOrder || order > MaxDrawOrder)
				throw std::runtime_error("Expected sheet placementIndex drawOrder (-99..99)");
			if (!orders.emplace(key, order).second)
				throw std::runtime_error("Duplicate draw order for the same placement");
		});
		// Zero is automatic. Normalize it after checking for duplicate keys.
		for (auto it = orders.begin(); it != orders.end(); )
			if (it->second == 0) it = orders.erase(it);
			else ++it;
		return orders;
	}

#ifdef _WIN32
	void SaveDrawOrders(Id id, const DrawOrders& orders)
	{
		std::ostringstream file;
		file << "# sheet placementIndex drawOrder (zero-based index, 0 = automatic)\n";
		for (const auto& entry : orders)
		{
			const int order = entry.second;
			if (order == 0)
				continue;
			if (order < -MaxDrawOrder || order > MaxDrawOrder)
				throw std::runtime_error("Draw order must be between -99 and 99");
			WritePlacementKey(file, entry.first);
			file << ' ' << order << '\n';
		}
		SaveMapOverrides(id, "DrawOrder", file.str());
	}

#endif
	PlacementLayout ReadPlacementLayout(Id id)
	{
		const auto file = "PlacementOffsets\\" + std::to_string(id) + ".txt";
		PlacementLayout layout;
		bool hasNext = false;
		ReadLines(file, ReadText(file, true), [&](std::istringstream& row)
		{
			// The original four-field offset rows remain valid even for sheets named "add" or "remove".
			std::vector<std::string> fields;
			while (!row.eof())
			{
				row >> std::ws;
				if (row.eof() || row.peek() == '#') break;
				std::string field;
				if (!(row >> field) || fields.size() == 6)
					throw std::runtime_error("Invalid placement entry");
				fields.push_back(field);
			}
			auto number = [&](size_t column)
			{
				std::istringstream value(fields[column]);
				int n;
				if (!(value >> n) || !value.eof()) throw std::runtime_error("Expected integer placement value");
				return n;
			};
			auto index = [&](size_t column)
			{
				const int n = number(column);
				if (n < 0) throw std::runtime_error("Negative placement ID");
				return static_cast<unsigned>(n);
			};
			if (fields.size() == 4)
			{
				DrawOrderKey key{ FileName(fields[0], ""), index(1) };
				if (!layout.offsets.emplace(key, PlacementOffset{ number(2), number(3) }).second)
					throw std::runtime_error("Duplicate offset for the same placement");
			}
			else if (fields.size() == 2 && fields[0] == "next")
			{
				if (hasNext) throw std::runtime_error("Duplicate next placement ID");
				hasNext = true;
				layout.nextId = index(1);
			}
			else if (fields.size() == 3 && fields[0] == "remove")
			{
				if (!layout.removed.emplace(FileName(fields[1], ""), index(2)).second)
					throw std::runtime_error("Duplicate removed placement");
			}
			else if (fields.size() == 6 && fields[0] == "add")
			{
				const auto serial = index(2);
				if (!serial || serial >= AddedPlacementBase) throw std::runtime_error("Invalid added placement ID");
				DrawOrderKey key{ FileName(fields[1], ""), AddedPlacementBase + serial };
				AddedPlacement item{ index(3), { number(4), number(5) } };
				if (!layout.added.emplace(key, item).second)
					throw std::runtime_error("Duplicate added placement");
			}
			else throw std::runtime_error("Invalid placement entry");
		});
		CheckPlacementLayout(id, layout);
		for (auto it = layout.offsets.begin(); it != layout.offsets.end(); )
			if (it->second == PlacementOffset{}) it = layout.offsets.erase(it);
			else ++it;
		return layout;
	}

#ifdef _WIN32
	void SavePlacementLayout(Id id, const PlacementLayout& layout)
	{
		CheckPlacementLayout(id, layout);
		std::ostringstream file;
		file << "# sheet placementIndex dx dy (zero-based index, offsets in cells from original placement)\n";
		if (layout.nextId != 1)
			file << "# next serial | add sheet serial sourceIndex dx dy\nnext " << layout.nextId << '\n';
		for (const auto& entry : layout.added)
		{
			file << "add ";
			WritePlacementKey(file, { entry.first.first, entry.first.second - AddedPlacementBase });
			const auto& item = entry.second;
			file << ' ' << item.source << ' ' << item.shift.x << ' ' << item.shift.y << '\n';
		}
		for (const auto& key : layout.removed)
		{
			file << "remove ";
			WritePlacementKey(file, key);
			file << '\n';
		}
		for (const auto& entry : layout.offsets)
		{
			const auto offset = entry.second;
			if (offset == PlacementOffset{}) continue;
			WritePlacementKey(file, entry.first);
			file << ' ' << offset.x << ' ' << offset.y << '\n';
		}
		SaveMapOverrides(id, "PlacementOffsets", file.str());
	}

#endif
	PlacementOffset HomeFixtureOffset(const wchar_t* sheet)
	{
		// The client and server pin interactive furniture to the same saved cells.
		static const auto layout = []() -> PlacementLayout
		{
			try { return ReadPlacementLayout(HeroHomeId); }
			catch (const std::exception& error)
			{
#ifdef _WIN32
				::OutputDebugStringA(error.what());
#else
				fprintf(stderr, "%s\n", error.what());
#endif
			}
			return {};
		}();
		const auto it = layout.offsets.find({ sheet, 0 });
		return it == layout.offsets.end() ? PlacementOffset{} : it->second;
	}

	std::vector<Portal> ReadPortals()
	{
		auto pending = Data();
		pending.portals = ParsePortals();
		Validate(pending);
		Storage().portals = std::move(pending.portals);
		return Data().portals;
	}

#ifdef _WIN32
	void SavePortals(const std::vector<Portal>& portals)
	{
		auto pending = Data();
		pending.portals = portals;
		for (auto& map : pending.maps)
			map.grid = ReadGrid(map);
		Validate(pending);
		for (const auto& map : pending.maps)
			CheckSpawnCapacity(pending, map);

		std::ostringstream file;
		file << "# fromMap x y direction toMap destX destY\n"
			 << "# Each row is one way. L/R/U/D = left/right/up/down.\n";
		for (const auto& p : portals)
			file << p.from << ' ' << p.x << ' ' << p.y << ' ' << p.direction << ' '
				 << p.to << ' ' << p.destX << ' ' << p.destY << '\n';
		ReplaceFileContents(ResourceRoot() + L"Data\\Portals.txt", file.str());
		Storage().portals = std::move(pending.portals);
	}

	void ReloadGrid(Id id)
	{
		auto pending = Data();
		auto& map = Lookup(pending, id);
		map.grid = ReadGrid(map);
		Validate(pending);
		Lookup(Storage(), id).grid = std::move(map.grid);
	}

	void SaveGrid(Id id, const Grid& rows)
	{
		CheckGrid(rows, id);
		auto pending = Data();
		pending.portals = ParsePortals();
		auto& map = Lookup(pending, id);
		map.grid = rows;
		Validate(pending);
		CheckSpawnCapacity(pending, map);

		std::ostringstream file;
		file << Columns(id) << '\n' << Rows(id) << '\n';
		for (int y = 0; y < Rows(id); ++y)
			file << rows[y].substr(0, Columns(id)) << '\n';
		ReplaceFileContents(ResourceRoot() + map.CollisionPath(), file.str());
		Lookup(Storage(), id).grid = rows;
	}
#endif
}
