#include "pch.h"
#include "TownResident.h"
#include "ResMgr.h"
#include "../Common/ResidentHomes.h"
#include "../Common/DayClock.h"
#include <algorithm>

namespace
{
	// The outfit, umbrella and bedding sheets pack both street casts in dialogue ID order.
	int StreetColumn(uint32 id)
	{
		int column = 0;
		for (uint32 i = 0; i < id; ++i)
			if (ResidentHomes::House(i)) ++column;
		return column;
	}
}

TownResident::TownResident(uint32 id, int column, Vec2Int home, Vec2Int pivot)
	: _id(id), _ball(column == 6), _fixed(false), _seated(column == 1),
	_seatPivot(pivot), _from(home), _to(home)
{
	auto* res = GET(ResMgr);
	const bool host = column >= VillageMap::FirstHillHostColumn;
	const bool hill = column >= VillageMap::FirstHillColumn;
	const bool neighbor = column >= VillageMap::FirstNeighborColumn;
	const bool school = column >= VillageMap::FirstSchoolColumn;
	const int frameColumn = host ? column - VillageMap::FirstHillHostColumn :
		hill ? column - VillageMap::FirstHillColumn :
		neighbor ? column - VillageMap::FirstNeighborColumn :
		school ? column - VillageMap::FirstSchoolColumn : static_cast<int>(id);
	const wstring key = host ? L"HillHosts" : hill ? L"HillCast" :
		neighbor ? L"NeighborsCast" : school ? L"SchoolPeople" : L"NeutiCast";
	const auto* file = host ? VillageMap::Art::HillHosts : hill ? VillageMap::Art::Hill :
		neighbor ? VillageMap::Art::Neighbors : school ? VillageMap::Art::School : VillageMap::Art::Town;
	auto* sheet = res->LoadTexture(key, file);
	auto* shadows = res->LoadTexture(L"NeutiShadows", VillageMap::Art::Shadows);
	_shadow.SetSprite(res->CreateSprite(_ball ? L"BallShadow" : L"ResidentShadow",
		shadows, _ball ? 32 : 0, 0, 32, 32));
	_shadow.SetPivot({ 16, 14 });
	_shadow.SetAlpha(true);

	// The atlas has standing, first stride and second stride for each direction.
	int row = 0;
	for (Dir dir : { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP })
	{
		for (auto& frame : _frames[dir])
		{
			frame = res->CreateSprite(std::format(L"{}_{}_{}", key, frameColumn, row),
				sheet, frameColumn * 32, row * 64, 32, 64);
			++row;
		}
	}
	_portrait = _frames[DIR_DOWN][0];
	SetAlpha(true);
	SetPivot(_seated ? pivot : Vec2Int{ 16, 48 });
	if (column == 2)
		_dir = DIR_UP;
	UpdatePose();
}

// Fixed seats need a single map pose and may have a different front-facing portrait.
TownResident::TownResident(uint32 id, Vec2Int home, Vec2Int pivot, Sprite* pose, Sprite* portrait)
	: _id(id), _ball(false), _fixed(true), _seated(true), _seatPivot(pivot),
	_portrait(portrait), _from(home), _to(home)
{
	SetAlpha(true);
	SetPivot(pivot);
	SetSprite(pose);
	SetPos({ (home.x + 0.5f) * VillageMap::CellSize, (home.y + 0.5f) * VillageMap::CellSize });
}

std::optional<std::pair<Vec2Int, Vec2Int>> TownResident::ReservedCells() const
{
	if (_ball || IsPlacementHidden())
		return std::nullopt;
	if (_sleeping)
		return std::pair{ Vec2Int{ _to.x, _to.y - 1 }, _to };
	return std::pair{ _from, _to };
}

Vec2Int TownResident::TalkCell(Vec2Int from) const
{
	// Like the server, prefer the nearer end of a reserved step.
	auto distance = [from](Vec2Int pos) { return abs(from.x - pos.x) + abs(from.y - pos.y); };
	const Vec2Int first = _sleeping ? Vec2Int{ _to.x, _to.y - 1 } : _from;
	return distance(first) < distance(_to) ? first : _to;
}

void TownResident::Apply(const Protocol::ResidentStep& step)
{
	const auto inside = [](int x, int y) {
		return x >= 0 && x < VillageMap::Width && y >= 0 && y < VillageMap::Height;
	};
	if (_fixed || !inside(step.x(), step.y()) || !inside(step.to_x(), step.to_y()) ||
		!Protocol::DIR_TYPE_IsValid(step.dir()) || step.elapsed_ms() > step.duration_ms())
		return;

	_sleeping = step.sleeping() && !step.hidden() && ResidentHomes::House(_id);
	SetPlacementHidden(step.hidden());
	if (step.hidden())
	{
		_duration = 0;
		return;
	}

	_from = { step.x(), step.y() };
	_to = { step.to_x(), step.to_y() };
	_seated = step.seated();
	if (_sleeping)
	{
		_duration = 0;
		_hasUmbrella = false;
		// The flower house has a narrow passage beside the two right-hand mats.
		const int shift = ResidentHomes::House(_id) == 13 && _to.x == 13 ? 4 : 0;
		SetPivot({ 24 - shift, 56 });
		SetPos({ (_to.x + 0.5f) * VillageMap::CellSize, (_to.y + 0.5f) * VillageMap::CellSize });
		UpdateSleepPose();
		return;
	}

	SetPivot(_seated ? _seatPivot : Vec2Int{ 16, 48 });
	_dir = _seated ? DIR_DOWN : step.dir();
	_duration = step.duration_ms();
	_start = ::GetTickCount64() - step.elapsed_ms();
	RefreshOutfit();
	UpdatePose();
}

void TownResident::SetRaining(bool raining)
{
	if (_hasUmbrella == raining || _sleeping || _fixed || _ball || !ResidentHomes::House(_id))
		return;

	if (raining && !_rainFrames[DIR_DOWN][0])
	{
		const int column = StreetColumn(_id);
		auto* res = GET(ResMgr);
		auto* sheet = res->LoadTexture(L"TownUmbrellas", VillageMap::Art::Umbrellas);
		int row = 0;
		for (Dir dir : { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP })
		{
			for (auto& frame : _rainFrames[dir])
			{
				frame = res->CreateSprite(std::format(L"TownUmbrella_{}_{}", _id, row),
					sheet, column * UmbrellaWidth, row * UmbrellaHeight, UmbrellaWidth, UmbrellaHeight);
				++row;
			}
		}
		_umbrella.SetAlpha(true);
	}
	_hasUmbrella = raining;
	if (raining)
		UpdatePose();
}

void TownResident::Tick()
{
	SpriteActor::Tick();
	if (_sleeping)
		UpdateSleepPose();
	else if (!IsPlacementHidden() && (RefreshOutfit() || _duration))
		UpdatePose();
}

bool TownResident::RefreshOutfit()
{
	if (_fixed || _ball || !ResidentHomes::House(_id))
		return false;

	using Seasons::Season;
	const auto season = DayClock::CurrentSeason();
	if (_outfit == season)
		return false;
	_outfit = season;
	if (season == Season::Summer)
	{
		_portrait = _frames[DIR_DOWN][0];
		return true;
	}

	// Use the same walk cycle and grip positions in town, at home and in street views.
	// The original summer sheets remain the source of all other poses.
	const int column = StreetColumn(_id);
	const int block = season == Season::Spring ? 0 : season == Season::Autumn ? 1 : 2;
	auto* res = GET(ResMgr);
	auto* sheet = res->LoadTexture(L"TownOutfits", VillageMap::Art::Outfits);
	int row = block * 12;
	for (Dir dir : { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP })
	{
		for (auto& frame : _outfitFrames[dir])
		{
			frame = res->CreateSprite(std::format(L"TownOutfit_{}_{}", _id, row),
				sheet, column * 32, row * 64, 32, 64);
			++row;
		}
	}
	_portrait = _outfitFrames[DIR_DOWN][0];
	return true;
}

void TownResident::UpdateSleepPose()
{
	if (!_sleepFrames[0])
	{
		auto* res = GET(ResMgr);
		auto* sheet = res->LoadTexture(L"TownSleepers", VillageMap::Art::Sleepers);
		const int column = StreetColumn(_id);
		for (int i = 0; i < 2; ++i)
			_sleepFrames[i] = res->CreateSprite(std::format(L"TownSleep_{}_{}", _id, i),
				sheet, column * 48, i * 80, 48, 80);
	}
	// A one-pixel rise of the cover. Offset neighbours without a network animation timer.
	const auto phase = DayClock::WorldMillis() + _id * 719u;
	SetSprite(_sleepFrames[(phase / 1450) % 2]);
}

void TownResident::UpdatePose()
{
	const auto elapsed = ::GetTickCount64() - _start;
	const bool moving = elapsed < _duration;
	const float t = moving ? float(elapsed) / _duration : 1.f;
	constexpr int cell = VillageMap::CellSize;
	_pos.x = roundf((_from.x + 0.5f + (_to.x - _from.x) * t) * cell);
	_pos.y = roundf((_from.y + 0.5f + (_to.y - _from.y) * t) * cell);
	_shadow.SetPos(_pos);

	int frame = 0;
	if (moving)
	{
		constexpr int stride[] = { 0, 1, 0, 2 };
		frame = _ball ? static_cast<int>((elapsed / 55) % 3) : stride[static_cast<int>(t * 4) % 4];
	}
	SetSprite(_outfit == Seasons::Season::Summer ? _frames[_dir][frame] : _outfitFrames[_dir][frame]);
	if (HasUmbrella())
	{
		_umbrella.SetPos(_pos);
		_umbrella.SetPivot({ UmbrellaWidth / 2, _pivot.y + UmbrellaTop });
		_umbrella.SetSprite(_rainFrames[_dir][frame]);
	}
}

void TownResident::DrawAt(HDC dc, Vec2 screen) const
{
	if (IsPlacementHidden()) return;
	if (!_seated && !_sleeping)
		_shadow.RenderPreview(dc, screen, 255);
	RenderPreview(dc, screen, 255);
	if (HasUmbrella())
		_umbrella.RenderPreview(dc, screen, 255);
}

void TownResident::Render(HDC hdc)
{
	if (IsPlacementHidden()) return;
	if (!_seated && !_sleeping)
		_shadow.Render(hdc);
	SpriteActor::Render(hdc);
	if (HasUmbrella())
		_umbrella.Render(hdc);
}
