#include "pch.h"
#include "Player.h"
#include "PlayerArt.h"
#include "../Common/Skills.h"
#include "GameScene.h"
#include "Arrow.h"
#include "HitEffect.h"
#include "InputMgr.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "CameraComponent.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include "Texture.h"
#include <algorithm>

namespace
{
	struct PlayerLabelFont
	{
		HFONT handle = ::CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			HANGUL_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Dotum");
		~PlayerLabelFont() { ::DeleteObject(handle); }
	};
}

Player::Player(Protocol::PlayerCharacter character)
{
	info.set_character(character);
	_stat.speed = 200.f;
	const auto& art = PlayerArt::For(character);
	auto* resources = GET(ResMgr);
	_gearAtlas = resources->GetTexture(art.Key(L"Gear"));
	_clothesAtlas = resources->GetTexture(art.Key(L"Clothes"));

	int dir = 0;
	for (const wchar_t* suffix : { L"Up", L"Down", L"Left", L"Right" })
	{
		_flipbookIdle[dir] = resources->GetFlipbook(art.Key(L"FB_Idle") + suffix);
		_flipbookMove[dir] = resources->GetFlipbook(art.Key(L"FB_Move") + suffix);
		_flipbookAttack[dir] = resources->GetFlipbook(art.Key(L"FB_Attack") + suffix);
		_flipbookBow[dir] = resources->GetFlipbook(art.Key(L"FB_Bow") + suffix);
		++dir;
	}
}

Player::~Player()
{

}

void Player::BeginPlay()
{
	Super::BeginPlay();

	SetState(MOVE);
	SetState(IDLE);
}

void Player::Tick()
{
	Super::Tick();
}

void Player::Render(HDC hdc)
{
	if (!info.resting() || info.map_id() != VillageMap::HeroHomeId)
	{
		Super::Render(hdc);
		_fishing.Render(hdc, _pos, info.objectid() == GET(SceneMgr)->GetMyPlayerId());
		return;
	}

	auto* bed = GET(ResMgr)->GetSprite(L"HeroHomeBed");
	if (!bed || bed->GetSize().x < 46 || bed->GetSize().y < 70)
		return Super::Render(hdc);

	// The 1x bed is centered on the sleeping cell. Sample in sprite space.
	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	const int x = int(_pos.x) - int(camera.x) + GWinSizeX / 2;
	const int y = int(_pos.y) - int(camera.y) + GWinSizeY / 2;
	const auto phase = ::GetTickCount64() % 2400;
	const int fold = y - 17 - (phase < 1200 ? 1 : 0);
	HDC bedding = bed->GetDC();
	const int bedCenterX = bed->GetPos().x + bed->GetSize().x / 2;
	const int bedCenterY = bed->GetPos().y + bed->GetSize().y / 2;
	::SetStretchBltMode(hdc, COLORONCOLOR);
	::StretchBlt(hdc, x - 23, y - 34, 46, fold - (y - 34), bedding, bedCenterX - 23, bedCenterY - 35, 46, 1, SRCCOPY);

	const auto& idle = _flipbookIdle[DIR_DOWN]->GetInfo();
	const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	::AlphaBlend(hdc, x - 32, y - 50, 64, 38, idle.texture->GetDC(),
		(idle.start + 3) * idle.size.x, idle.line * idle.size.y, 64, 38, blend);
	RenderGear(hdc, info.top(), idle, 3, x - 32, y - 50, 38);
	::BitBlt(hdc, x - 23, fold, 46, 10, bedding, bedCenterX - 23, bedCenterY - 34, SRCCOPY);
	::StretchBlt(hdc, x - 23, fold + 10, 46, y + 22 - (fold + 10), bedding, bedCenterX - 23, bedCenterY - 24, 46, 46, SRCCOPY);

	// Two small pixel Zs float above the pillow.
	for (int i = 0; i < 2; ++i)
	{
		const int left = x + 19 + 7 * i;
		const int top = y - 48 - 7 * i - int(phase / 800);
		const int width = 5 + i;
		for (int row = 0; row < width; ++row)
		{
			const bool edge = row == 0 || row == width - 1;
			const int start = edge ? left : left + width - row - 1;
			for (int col = start; col < start + (edge ? width : 1); ++col)
			{
				::SetPixelV(hdc, col + 1, top + row + 1, RGB(255, 244, 201));
				::SetPixelV(hdc, col, top + row, RGB(61, 40, 44));
			}
		}
	}
}

void Player::RenderFrame(HDC dc, const FlipbookInfo& clip, int32 frame, int x, int y) const
{
	Super::RenderFrame(dc, clip, frame, x, y);
	if (clip.layerStart < 0) return;

	auto draw = [&](Protocol::GearItem item)
	{
		RenderGear(dc, item, clip, frame, x, y, clip.size.y);
	};
	// The shirt hem covers the waistband, and the weapon stays in front of both.
	draw(info.bottom());
	draw(info.top());
	if (!_fishing.Active()) draw(info.weapon());
}

void Player::RenderGear(HDC dc, Protocol::GearItem item, const FlipbookInfo& clip, int32 frame,
	int x, int y, int height) const
{
	if (item == Protocol::GEAR_NONE) return;
	const int index = PlayerArt::For(info.character()).GearIndex(item);
	if (index < 0) return;
	const bool clothing = index >= PlayerArt::ClothesStart;
	Texture* atlas = clothing ? _clothesAtlas : _gearAtlas;
	if (!atlas) return;
	const int block = clothing ? index - PlayerArt::ClothesStart : index;
	const int sx = (clip.layerStart + frame) * clip.size.x;
	const int sy = (block * 4 + clip.line) * clip.size.y;
	const BLENDFUNCTION alpha{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	::AlphaBlend(dc, x, y, clip.size.x, height, atlas->GetDC(), sx, sy, clip.size.x, height, alpha);
}

void Player::RenderPortrait(HDC dc, int centerX, int bottom) const
{
	const auto* idle = _flipbookIdle[DIR_DOWN];
	if (!idle) return;
	const auto& clip = idle->GetInfo();
	const int frames = clip.end - clip.start + 1;
	if (!clip.texture || frames <= 0) return;

	const int frameMs = (std::max)(1, int(clip.duration * 1000 / frames));
	const int frame = int((::GetTickCount64() / frameMs) % frames);
	RenderFrame(dc, clip, frame, centerX - clip.size.x / 2, bottom - clip.size.y);
}

void Player::PlaySkill(GameScene& scene, const Protocol::S_SkillCast& cast)
{
	const auto id = static_cast<Skills::Id>(cast.skill());
	if (info.hp() <= 0 || info.state() == DEAD) return;
	if (info.objectid() != GET(SceneMgr)->GetMyPlayerId())
	{
		SetDir(cast.dir());
		if (Skills::Range(id) > 0)
		{
			SetState(SKILL);
			Reset();
		}
	}
	if (id == Skills::Shot)
		Arrow::ShowSkillShot(scene, *this, cast.dir(), Skills::Range(id));
	else if (id == Skills::Punch && info.dir() == cast.dir())
		scene.SpawnObject<HitEffect>(GetFrontCellPos())->SetPunchStyle();
	else if (id == Skills::Heal)
		_healUntil = ::GetTickCount64() + 750;
	else if (id == Skills::Dodge)
		_dodgeUntil = ::GetTickCount64() + cast.duration_ms();
}

void Player::RenderOverlay(HDC hdc)
{
	const bool local = info.objectid() == GET(SceneMgr)->GetMyPlayerId();
	const auto now = ::GetTickCount64();
	if ((local && now >= _healUntil && now >= _dodgeUntil) || info.state() == DEAD ||
		info.hp() <= 0 || info.maxhp() <= 0 || !_flipbook)
		return;

	// Follow the interpolated sprite, including the same camera rounding as FlipbookActor.
	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	const int x = int(_pos.x) - int(camera.x) + GWinSizeX / 2;
	const int head = int(_pos.y) - int(camera.y) + GWinSizeY / 2
		- _flipbook->GetInfo().size.y + GPixcelHeight / 2;
	constexpr int halfLabel = 84;
	if (x < -halfLabel || x > GWinSizeX + halfLabel || head <= 0 || head > GWinSizeY + 26)
		return;

	// Green crosses rise on a confirmed heal. Blue glints last as long as the evasion.
	if (now < _healUntil || now < _dodgeUntil)
	{
		const bool heal = now < _healUntil;
		for (int i = 0; i < 4; ++i)
		{
			const int k = (int((now / 16) % 44) + 11 * i) % 44;
			const int px = x + (i % 2 ? 1 : -1) * (15 + (k / 6) % 4);
			const int py = head + 50 - k;
			const auto color = heal ? RGB(104,226,141) : RGB(105,207,246);
			for (int j = -3; j <= 3; ++j)
			{
				::SetPixelV(hdc, px+j, py, color);
				::SetPixelV(hdc, px, py+j, color);
			}
			::SetPixelV(hdc, px, py, RGB(255,248,201));
		}
	}
	if (local) return;
	const int saved = ::SaveDC(hdc);
	if (!saved) return;
	static const PlayerLabelFont font;
	::SelectObject(hdc, font.handle);
	::SetBkMode(hdc, TRANSPARENT);
	::SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
	const bool generated = info.name().starts_with("Player ") || info.name().find_first_not_of(" \t\r\n") == string::npos;
	const auto label = generated ? std::format(L"{} {}", PlayerArt::Name(info.character()), info.objectid())
		: CoreUtil::TrnWstr(info.name());
	const int top = head - 9;
	auto drawName = [&](int dx, int dy) {
		RECT r{ x - halfLabel + dx, top - 16 + dy, x + halfLabel + dx, top - 1 + dy };
		::DrawTextW(hdc, label.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	};
	::SetTextColor(hdc, RGB(28, 29, 38));
	for (int dy = -1; dy <= 1; ++dy)
		for (int dx = -1; dx <= 1; ++dx)
			if (dx || dy) drawName(dx, dy);
	::SetTextColor(hdc, RGB(178, 255, 231));
	drawName(0, 0);

	// Keep a visible sliver at low HP and reserve a full bar for full health.
	constexpr int width = 44;
	const int left = x - width / 2;
	const int fill = info.hp() >= info.maxhp() ? width :
		std::clamp(int(std::lround(double(info.hp()) * width / info.maxhp())), 1, width - 1);
	auto paint = [&](int x0, int y0, int w, int h, COLORREF color) {
		RECT r{ x0, y0, x0 + w, y0 + h };
		::SetDCBrushColor(hdc, color);
		::FillRect(hdc, &r, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	};
	paint(left - 1, top, width + 2, 6, RGB(47, 24, 25));
	paint(left - 2, top + 1, width + 4, 4, RGB(47, 24, 25));
	paint(left, top + 1, width, 4, RGB(88, 55, 50));
	paint(left, top + 1, fill, 1, RGB(255, 153, 112));
	paint(left, top + 2, fill, 2, RGB(238, 76, 66));
	paint(left, top + 4, fill, 1, RGB(180, 49, 50));
	::RestoreDC(hdc, saved);
}

void Player::TickIdle()
{

}

void Player::SyncCombatStats()
{
	_stat.hp = info.hp();
	_stat.maxHp = info.maxhp();
	_stat.attack = info.attack();
	_stat.defence = info.defence();
}

void Player::ApplyLevelStats(uint32 level)
{
	if (level == 0 || level > PlayerStats::LevelFromExperience(UINT32_MAX))
		return;

	const auto stats = PlayerStats::AtLevel(level);
	if (stats.maxHp < info.maxhp())
		return;

	// Keep existing injury and spent MP when the pool sizes increase.
	const int32 hpGain = stats.maxHp - info.maxhp();
	info.set_maxhp(stats.maxHp);
	info.set_attack(stats.attack + Equipment::Bonus(info.weapon()));
	RecoverHp(hpGain);
	if (info.hp() > 0 && info.state() != DEAD)
		_stat.mp += stats.maxMp - _stat.maxMp;
	_stat.maxMp = stats.maxMp;
	SyncCombatStats();
}

void Player::ApplyRemoteMove(const Protocol::ObjectInfo& update)
{
	// S_Move carries the punch start. Keep the queued walk and the equipped weapon intact.
	if (update.state() == SKILL)
	{
		info.set_dir(update.dir());
		info.set_state(SKILL);
		SetFlipbook(_flipbookAttack[info.dir()]);
		Reset(); // Two swings in the same direction can arrive on consecutive frames.
		return;
	}

	// Compare consecutive server cells, never the lagging sprite position.
	const Vec2Int from = GetCellPos();
	const Vec2Int to{ update.posx(), update.posy() };
	const int cells = abs(to.x - from.x) + abs(to.y - from.y);
	constexpr size_t maxSteps = 5;
	const bool walk = cells == 1 && update.state() == MOVE && _remoteSteps.size() < maxSteps;
	const bool snap = cells != 0 && !walk;

	// Collision, targeting and arrow direction always use the latest server data.
	// Hits and heals arrive separately from movement.
	info.set_dir(update.dir());
	info.set_state(update.state());
	SetCellPos(to, snap);
	if (snap)
	{
		// Portals arrive IDLE. A discontinuity or excessive backlog also starts a new path.
		_remoteSteps.clear();
		_remoteDelay = 0.f;
		if (info.state() == MOVE) info.set_state(IDLE);
	}
	else if (walk)
	{
		// Absorb small timing differences once per continuous walk, not once per tile.
		if (_remoteSteps.empty()) _remoteDelay = 0.05f;
		_remoteSteps.push_back({ _destPos, info.dir() });
	}
	else if (!_remoteSteps.empty() && info.state() == IDLE)
	{
		// A blocked turn reports the same cell. Finish walking before facing the wall.
		info.set_state(MOVE);
	}
	UpdateAnimation();
}

void Player::AdvanceRemoteWalk(float dt)
{
	if (_remoteSteps.size() > 1) _remoteDelay = 0.f;
	const float wait = (std::min)(_remoteDelay, dt);
	_remoteDelay -= wait;
	dt -= wait;
	if (dt <= 0.f) return;

	// Catch up gradually after a burst. A normal early update keeps regular speed.
	const float pending = (_remoteSteps.front().target - _pos).Length()
		+ float(_remoteSteps.size() - 1) * GPixcelWidth;
	const float speedScale = 1.f + std::clamp((pending / GPixcelWidth - 1.5f) * 0.5f, 0.f, 0.5f);
	float travel = _stat.speed * speedScale * (std::min)(dt, 0.05f);
	while (travel > 0.f && !_remoteSteps.empty())
	{
		Vec2 delta = _remoteSteps.front().target - _pos;
		const float remaining = delta.Length();
		_walkDistance += (std::min)(travel, remaining);
		if (travel < remaining)
		{
			_pos += delta * (travel / remaining);
			return;
		}

		// Spend leftover distance on the next segment, including turns.
		_pos = _remoteSteps.front().target;
		travel -= remaining;
		_remoteSteps.pop_front();
		if (info.state() == MOVE)
		{
			if (_remoteSteps.empty()) SetState(IDLE);
			else UpdateAnimation();
		}
	}
}

void Player::TickMove()
{
	if (!_remoteSteps.empty())
	{
		AdvanceRemoteWalk(DT);
		return;
	}

	// 한 틱에 최대 한 칸만 이동하고, 경계에서 남은 거리는 다음 칸에 사용한다.
	float travel = (std::min)(_stat.speed * DT, static_cast<float>(GPixcelWidth));
	while (travel > 0.f)
	{
		Vec2 delta = _destPos - _pos;
		const float remaining = delta.Length();
		if (remaining == 0.f || remaining > GPixcelWidth)
		{
			// 새 목적지가 없거나 위치 보정이 필요한 경우 걷기를 종료한다.
			_pos = _destPos;
			SetState(IDLE);
			return;
		}

		const Vec2 previous = _pos;
		if (travel < remaining)
			_pos += delta * (travel / remaining);
		else
			_pos = _destPos;

		_walkDistance += (_pos - previous).Length();
		if ((_destPos - _pos).LengthSquared() > 0.f)
			return;

		travel -= remaining;
		if (!TryMove())
			return;
	}
}

bool Player::TryMove()
{
	// Only MyPlayer can request another local step.
	return false;
}

void Player::TickAnimation()
{
	if (info.state() != MOVE)
	{
		_walkDistance = 0.f;
		Super::TickAnimation();
		return;
	}

	// 세 칸을 걸으면 양발이 한 주기를 완성한다.
	constexpr float cycleDistance = 3.f * GPixcelWidth;
	_walkDistance = std::fmod(_walkDistance, cycleDistance);
	const FlipbookInfo& walk = _flipbook->GetInfo();
	const int32 frameCount = walk.end - walk.start + 1;
	_idx = static_cast<int32>(_walkDistance * frameCount / cycleDistance);
}

void Player::TickSkill()
{
	// An attack can arrive before the last segment has finished rendering.
	if (!_remoteSteps.empty()) AdvanceRemoteWalk(DT);

	if (IsAnimationEnded())
		SetState(IDLE);
}

void Player::UpdateAnimation()
{
	switch (info.state())
	{
	case IDLE:
		SetFlipbook(_flipbookIdle[info.dir()]);
		break;
	case MOVE:
		SetFlipbook(_flipbookMove[_remoteSteps.empty() ? info.dir() : _remoteSteps.front().facing]);
		break;
	case SKILL:
		SetFlipbook(UsesBow() ? _flipbookBow[info.dir()] : _flipbookAttack[info.dir()]);
		break;
	}
}