#include "pch.h"
#include "TownResident.h"
#include "ResMgr.h"
#include "../Common/VillageMap.h"
#include <algorithm>

TownResident::TownResident(uint32 id, int column, Vec2Int home, Vec2Int pivot)
	: _id(id), _ball(column == 6), _seated(column == 1), _from(home), _to(home)
{
	auto* res = GET(ResMgr);
	const bool neighbor = column >= VillageMap::FirstNeighborColumn;
	const bool school = !neighbor && column >= VillageMap::FirstSchoolColumn;
	const int frameColumn = neighbor ? column - VillageMap::FirstNeighborColumn :
		school ? column - VillageMap::FirstSchoolColumn : static_cast<int>(id);
	const wstring key = neighbor ? L"NeighborsCast" : school ? L"SchoolPeople" : L"NeutiCast";
	const auto* file = neighbor ? VillageMap::Art::Neighbors : school ? VillageMap::Art::School : VillageMap::Art::Town;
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
	: _id(id), _ball(false), _seated(true), _portrait(portrait), _from(home), _to(home)
{
	SetAlpha(true);
	SetPivot(pivot);
	SetSprite(pose);
	SetPos({ (home.x + 0.5f) * VillageMap::CellSize, (home.y + 0.5f) * VillageMap::CellSize });
}

std::optional<std::pair<Vec2Int, Vec2Int>> TownResident::ReservedCells() const
{
	if (_ball)
		return std::nullopt;
	return std::pair{ _from, _to };
}

Vec2Int TownResident::TalkCell(Vec2Int from) const
{
	// Like the server, prefer the nearer end of a reserved step.
	auto distance = [from](Vec2Int pos) { return abs(from.x - pos.x) + abs(from.y - pos.y); };
	return distance(_from) < distance(_to) ? _from : _to;
}

void TownResident::Apply(const Protocol::ResidentStep& step)
{
	const auto inside = [](int x, int y) {
		return x >= 0 && x < VillageMap::Width && y >= 0 && y < VillageMap::Height;
	};
	if (_seated || !inside(step.x(), step.y()) || !inside(step.to_x(), step.to_y()) ||
		!Protocol::DIR_TYPE_IsValid(step.dir()) || step.elapsed_ms() > step.duration_ms())
		return;

	_from = { step.x(), step.y() };
	_to = { step.to_x(), step.to_y() };
	_dir = step.dir();
	_duration = step.duration_ms();
	_start = ::GetTickCount64() - step.elapsed_ms();
	UpdatePose();
}

void TownResident::Tick()
{
	SpriteActor::Tick();
	if (_duration)
		UpdatePose();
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
	SetSprite(_frames[_dir][frame]);
}

void TownResident::Render(HDC hdc)
{
	if (!_seated)
		_shadow.Render(hdc);
	SpriteActor::Render(hdc);
}
