#include "pch.h"
#include "TopPanel.h"
#include "Utils.h"

TopPanel::TopPanel()
{
}

TopPanel::~TopPanel()
{
}

void TopPanel::BeginPlay()
{
	Super::BeginPlay();
}

void TopPanel::Tick()
{
	Super::Tick();
}

void TopPanel::Render(HDC hdc)
{
	Utils::DrawRectColored(hdc, _pos, _size.x, _size.y, RGB(255, 0, 0));
}
