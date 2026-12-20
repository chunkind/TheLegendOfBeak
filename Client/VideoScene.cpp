#include "pch.h"
#include "VideoScene.h"
#include "ResMgr.h"
#include "Video.h"
#include "SceneMgr.h"
#include "InputMgr.h"

void VideoScene::Init()
{
	auto* resources = GET(ResMgr);
	const auto path = resources->GetResourcePath() / L"Media" / L"intro.wmv";
	_currentVideo = resources->LoadVideo(L"intro", path.wstring());
}

void VideoScene::Update()
{
	if (_currentVideo && !_currentVideo->IsEnd())
	{
		auto* input = GET(InputMgr);
		if (input->GetButtonDown(KeyType::Enter) || input->GetButtonDown(KeyType::SpaceBar) ||
			input->GetButtonDown(KeyType::Esc) || input->GetButtonDown(KeyType::LeftMouse))
			_currentVideo->Stop();
		else if (!_currentVideo->IsPlay())
			_currentVideo->Play();
		else
			_currentVideo->CheckEnd();

		if (!_currentVideo->IsEnd())
			return;
	}

	GET(SceneMgr)->ChangeScene(SceneType::MenuScene);
}
