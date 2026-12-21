#pragma once
#include "Scene.h"

class Texture;
namespace Protocol { class S_CharacterPreview; }

class MenuScene : public Scene
{
public:
	~MenuScene() override;
	void Init() override;
	void Update() override;
	void Render(HDC hdc) override;
	HCURSOR Pointer() const { return _pointer; }

private:
	void DrawCharacters(HDC dc, POINT mouse) const;
	bool _choosing = false;
	struct Portrait
	{
		Texture* idle = nullptr;
		Texture* gear = nullptr;
		Texture* clothes = nullptr;
		Texture* icons = nullptr;
	};
	Portrait _portraits[2]{};
	Texture* _gearIcons = nullptr;
	void BeginPreview();
	void DrawCard(HDC dc, int index, const Protocol::S_CharacterPreview* preview) const;
	bool TimedOut() const { return _seconds - _previewStart >= 3.f; }
	float _previewStart = 0;
	int _pendingStart = -1;
	HFONT _detail = nullptr;
	POINT Mouse() const;
	Texture* _town = nullptr;
	Texture* _album = nullptr;
	Texture* _chicken = nullptr;
	Texture* _cast = nullptr;
	Texture* _shadows = nullptr;
	HFONT _font = nullptr;
	HCURSOR _pointer = nullptr;
	POINT _lastMouse{};
	int _selected = 0;
	int _pressed = -1;
	float _seconds = 0;
};
