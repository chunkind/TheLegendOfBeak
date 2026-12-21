#include "pch.h"
#include "PlayerArt.h"
#include "EventTrigger.h"
#include "Sprite.h"
#include "Utils.h"
#include "InputMgr.h"
#include "Scene.h"
#include "SceneMgr.h"
#include "GameScene.h"

EventTrigger::EventTrigger()
{
	_layer = LAYER_EVENT;
}

EventTrigger::~EventTrigger()
{}

void EventTrigger::BeginPlay()
{
}

void EventTrigger::Tick()
{
	// 1단계: 대사 출력 중 -> Space 누르면 대화창 닫고 상점 열기
	if (_isStart && _isRender)
	{
		if (GET(InputMgr)->GetButtonDown(KeyType::SpaceBar))
		{
			_isStart = false;

			if (OpenShop() == false)
				EndEvent();
		}
		return;
	}

	// 2단계: 상점 열림 -> 상점창이 닫히면 이벤트 종료
	if (_isShopOpen)
	{
		GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
		ShopUI* shopUI = scene ? dynamic_cast<ShopUI*>(scene->GetUIByName("ShopUI")) : nullptr;

		if (shopUI == nullptr || shopUI->IsOpen() == false)
		{
			_isShopOpen = false;
			EndEvent();
		}
	}
}

bool EventTrigger::OpenShop()
{
	if (_shopItems.empty())
		return false;

	GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
	if (scene == nullptr)
		return false;

	ShopUI* shopUI = dynamic_cast<ShopUI*>(scene->GetUIByName("ShopUI"));
	if (shopUI == nullptr)
		return false;

	shopUI->Open(_shopTitle, _shopItems);
	_isShopOpen = true;
	return true;
}

void EventTrigger::EndEvent()
{
	if (_opener)
		_opener->SetState(IDLE);

	_opener = nullptr;
}

void EventTrigger::Render(HDC hdc)
{
	if (_isStart)
	{
		_isRender = true;

		if (_sprite == nullptr)
			return;

		// 32bit BMP(premultiplied alpha)의 알파 채널로 투명 처리 + 전체 반투명
		BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
		bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
		bf.BlendFlags = 0;                        // 예약된 값, 항상 0
		bf.SourceConstantAlpha = 255;          // 이미지 전체에 곱하는 투명도 (0~255)
		bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

		::SetStretchBltMode(hdc, COLORONCOLOR);

		constexpr int boxHeight = 192;
		constexpr int boxTop = GWinSizeY - boxHeight;
		::AlphaBlend(hdc,
			0, boxTop, GWinSizeX, boxHeight,
			_sprite->GetDC(),
			_sprite->GetPos().x,
			_sprite->GetPos().y,
			_sprite->GetSize().x,
			_sprite->GetSize().y,
			bf);

		if (!_shopTitle.empty())
		{
			const UINT previousAlign = ::SetTextAlign(hdc, TA_CENTER | TA_TOP);
			Utils::DrawText(hdc, { 145, boxTop + 3 }, _shopTitle, true, 16, RGB(78, 42, 27));
			::SetTextAlign(hdc, previousAlign);
		}

		const bool market = VillageMap::IsMarket(info.map_id());
		Utils::DrawText(hdc, { 40, boxTop + 42 },
			market ? std::format(L"어서 와, {}야. 오늘은 뭘 찾니?", PlayerArt::Name(PlayerArt::Selected())) :
			L"안녕하세요. 상점입니다.", true, 20, RGB(55, 30, 21));
		if (market)
			Utils::DrawText(hdc, { GWinSizeX - 248.f, boxTop + 136.f }, L"Space   물건 보기", true, 16, RGB(78, 42, 27));

	}
	else
	{
		_isRender = false;
	}
}
