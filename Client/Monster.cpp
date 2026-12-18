#include "pch.h"
#include "Monster.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "Player.h"
#include "HitEffect.h"
#include "Sprite.h"
#include <algorithm>

namespace
{
	constexpr float HpBarHoldSeconds = 2.f;
	constexpr int LabelHeight = 12;

	struct NameFont
	{
		HFONT handle = ::CreateFontW(-LabelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			HANGUL_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Dotum");
		~NameFont() { ::DeleteObject(handle); }
	};

	wstring DisplayName(const string& name)
	{
		// The generated spawn number is not a level. Preserve explicit UTF-8 names.
		if (name.empty() || name == "Monster" || name == "MonsterName" ||
			(name.starts_with("Monster ") && name.find_first_not_of("0123456789", 8) == string::npos))
			return L"닭";
		return CoreUtil::TrnWstr(name);
	}

	void DrawPart(HDC dc, Sprite* sprite, int x, int y, int width)
	{
		const auto src = sprite->GetPos();
		const int height = sprite->GetSize().y;
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		::AlphaBlend(dc, x, y, width, height, sprite->GetDC(), src.x, src.y, width, height, blend);
	}
}

Monster::Monster()
{
	for (int32 row = 0; row < 4; ++row)
	{
		const wstring suffix = std::to_wstring(row);
		_idle[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_idle_" + suffix);
		_move[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_move_" + suffix);
		_peck[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_peck_" + suffix);
		_hurt[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_hurt_" + suffix);
		_death[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_death_" + suffix);
	}
}

void Monster::Tick()
{
	Super::Tick();

	if (_hpBarHold > 0.f)
		_hpBarHold = (std::max)(0.f, _hpBarHold - DT);

	if (info.state() == DEAD && IsAnimationEnded())
	{
		if (GameScene* scene = GET(SceneMgr)->GetGameScene())
			scene->RemoveActor(this);
		return;
	}

	// A hit temporarily overrides the pose, not the server's movement or skill clock.
	if (_hurting && IsAnimationEnded())
	{
		_hurting = false;
		UpdateAnimation();
		if (info.state() == SKILL)
			SetClipTime(_peckTime);
	}
}

void Monster::RenderOverlay(HDC hdc)
{
	if (info.state() == DEAD || info.hp() <= 0 || info.maxhp() <= 0)
		return;

	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	const int center = int(_pos.x) - int(camera.x) + GWinSizeX / 2;
	// Leave three pixels above the highest comb in the 64px chicken frames.
	const int bottom = int(_pos.y) - int(camera.y) + GWinSizeY / 2 - 50;
	const bool showHp = info.hp() < info.maxhp() || _hpBarHold > 0.f;
	const int nameY = bottom - LabelHeight - 1 - (showHp ? 7 : 0);
	if (bottom <= 0 || nameY - 1 >= GWinSizeY)
		return;

	static const NameFont font;
	const auto name = DisplayName(info.name());
	const int length = static_cast<int>(name.size());
	const int saved = ::SaveDC(hdc);
	if (!saved)
		return;

	::SelectObject(hdc, font.handle);
	SIZE size = {};
	::GetTextExtentPoint32W(hdc, name.c_str(), length, &size);
	const int half = (size.cx + 1) / 2;
	const int extent = (std::max)(20, half + 14);
	if (center + extent > 0 && center - extent < GWinSizeX)
	{
		auto* resources = GET(ResMgr);
		COLORREF color = RGB(255, 241, 204);
		if (_nameplateStyle == NameplateStyle::Aggressive)
			color = RGB(255, 171, 151);
		else if (_nameplateStyle == NameplateStyle::Boss)
		{
			color = RGB(255, 215, 104);
			DrawPart(hdc, resources->GetSprite(L"MonsterBossLeft"), center - half - 14, nameY + 2, 11);
			DrawPart(hdc, resources->GetSprite(L"MonsterBossRight"), center + half + 3, nameY + 2, 11);
		}

		::SetTextAlign(hdc, TA_CENTER | TA_TOP | TA_NOUPDATECP);
		::SetBkMode(hdc, TRANSPARENT);
		::SetTextColor(hdc, RGB(52, 26, 24));
		for (int dy = -1; dy <= 1; ++dy)
			for (int dx = -1; dx <= 1; ++dx)
				if (dx || dy)
					::TextOutW(hdc, center + dx, nameY + dy, name.c_str(), length);
		::SetTextColor(hdc, color);
		::TextOutW(hdc, center, nameY, name.c_str(), length);

		if (showHp)
		{
			auto* track = resources->GetSprite(L"MonsterHpTrack");
			auto* fill = resources->GetSprite(L"MonsterHpFill");
			const auto frame = track->GetSize();
			const int width = fill->GetSize().x;
			const int left = center - frame.x / 2;
			const int top = bottom - frame.y;
			const int filled = info.hp() >= info.maxhp() ? width :
				std::clamp(int(std::lround(double(info.hp()) * width / info.maxhp())), 1, width - 1);
			DrawPart(hdc, track, left, top, frame.x);
			DrawPart(hdc, fill, left + 1, top + 1, filled);
		}
	}
	::RestoreDC(hdc, saved);
}

void Monster::TickMove()
{
	Vec2 delta = _destPos - _pos;
	const float remaining = delta.Length();
	const float travel = 50.f * DT;
	if (remaining <= travel)
	{
		_pos = _destPos;
		SetState(IDLE);
		return;
	}

	_pos += delta * (travel / remaining);
}

void Monster::StartPeck()
{
	// The server can send consecutive SKILL updates without an intervening IDLE.
	if (_hpBarHold > 0.f || info.hp() < info.maxhp())
		_hpBarHold = HpBarHoldSeconds;
	_peckTime = 0.f;
	SetState(SKILL);
	if (!_hurting)
		Reset();
}

void Monster::PlayHurt()
{
	if (info.state() == DEAD)
		return;

	_hpBarHold = HpBarHoldSeconds;
	_hurting = true;
	UpdateAnimation();
	Reset();
}

void Monster::TickSkill()
{
	const FlipbookInfo& peck = _peck[info.dir()]->GetInfo();
	const float impact = peck.frameEnds[3]; // Start of the fifth frame
	const float previous = _peckTime;
	_peckTime += DT;
	if (previous < impact && _peckTime >= impact)
	{
		GameScene* scene = GET(SceneMgr)->GetGameScene();
		if (scene)
		{
			const Vec2Int cell = GetFrontCellPos();
			if (Player* target = dynamic_cast<Player*>(scene->GetCreatureAt(cell)))
			{
				scene->SpawnObject<HitEffect>(cell);
				target->OnDamaged(this);
			}
		}
	}

	if (_peckTime >= peck.duration)
	{
		_peckTime = 0.f;
		SetState(IDLE);
	}
}

void Monster::UpdateAnimation()
{
	const Dir dir = info.dir();
	if (info.state() == DEAD)
	{
		_hurting = false;
		SetFlipbook(_death[dir]);
	}
	else if (_hurting)
		SetFlipbook(_hurt[dir]);
	else if (info.state() == SKILL)
		SetFlipbook(_peck[dir]);
	else if (info.state() == MOVE)
		SetFlipbook(_move[dir]);
	else
		SetFlipbook(_idle[dir]);
}
