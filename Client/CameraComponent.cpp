#include "pch.h"
#include "CameraComponent.h"
#include "Actor.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include <algorithm>
#include <cmath>

CameraComponent::CameraComponent()
{

}

CameraComponent::~CameraComponent()
{
}

void CameraComponent::BeginPlay()
{

}

/**
* clamp(값, 최소, 최대)
  - 값이 최소보다 작으면 → 최소 반환
  - 값이 최대보다 크면 → 최대 반환
  - 범위 안이면 → 그대로 반환
  예시:
  clamp(50, 100, 500)   → 100  (50이 최소값 100보다 작으니까)
  clamp(300, 100, 500)  → 300  (범위 안이니까 그대로)
  clamp(700, 100, 500)  → 500  (700이 최대값 500보다 크니까)
*/
void CameraComponent::TickComponent()
{
    if (_owner == nullptr)
        return;

    // 카메라가 따라갈 대상(플레이어)의 월드 좌표
    Vec2 pos = _owner->GetPos();

    // 맵 전체 픽셀 크기 (타일 수 x 타일 픽셀 크기)
    const auto* scene = GET(SceneMgr)->GetGameScene();
    const auto map = scene ? scene->GetMapId() : 0;
    const float mapFullWidth = static_cast<float>(VillageMap::Columns(map) * GPixcelWidth);
    const float mapFullHeight = static_cast<float>(VillageMap::Rows(map) * GPixcelHeight);

    // Main01 lookout. Ease from the player's continuous position so reversing is immediate.
    if (map == 1)
    {
        constexpr float lookoutX = 51.f, lookoutY = 13.f;
        constexpr float halfWidth = 8.f, fadeCells = 6.f;
        constexpr float lift = (lookoutY + 0.5f) * GPixcelHeight - GWinSizeY / 2.f;
        auto weight = [](float t)
        {
            t = std::clamp(t, 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        };
        const float x = pos.x / GPixcelWidth - 0.5f;
        const float y = pos.y / GPixcelHeight - 0.5f;
        const float across = weight((halfWidth + fadeCells - std::abs(x - lookoutX)) / fadeCells);
        const float approach = weight((lookoutY + fadeCells - y) / fadeCells);
        pos.y -= lift * across * approach;
    }

    // 카메라 클램프: 화면 밖으로 맵이 벗어나지 않도록 제한
    // 최소값 = 화면 절반 (좌상단이 맵 원점 밖으로 안 나감)
    // 최대값 = 맵 크기 - 화면 절반 (우하단이 맵 끝 밖으로 안 나감)
    // Center a room smaller than the viewport without scaling it.
    auto center = [](float position, float extent, float view)
    {
        return extent <= view ? extent / 2.f : ::clamp(position, view / 2.f, extent - view / 2.f);
    };
    pos.x = center(pos.x, mapFullWidth, GWinSizeX);
    pos.y = center(pos.y, mapFullHeight, GWinSizeY);

    GET(SceneMgr)->SetCameraPos(pos);
}

void CameraComponent::Render(HDC hdc)
{

}
