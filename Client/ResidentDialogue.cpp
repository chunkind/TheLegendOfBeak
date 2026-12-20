#include "pch.h"
#include "QuickSlots.h"
#include "ResidentDialogue.h"
#include "TownResident.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "SceneMgr.h"
#include "ResMgr.h"
#include "Sprite.h"

namespace
{
	struct Conversation
	{
		const wchar_t* name;
		const wchar_t* pages[2];
	};

	// Placement order in neuti95_people.txt. Keep the empty slot for the ball.
	constexpr Conversation Lines[] = {
		{ L"준호", { L"야, 너도 매미 소리 들었어?\n네 집 대문 앞에서 딱 멈추더라.",
			L"아침에 여기서 매미 껍질만 일곱 개 찾았어.\n이따 학교 갈 때 하나 줄까?" } },
		{ L"느티나무 할머니", { L"아이고, 이리 와서 땀 좀 식혀라.\n여긴 해가 기울 때까지 그늘이란다.",
			L"네 엄마도 요만할 땐 여기서 놀았지.\n고무줄만 잡았다 하면 저녁밥도 잊고 말이야." } },
		{ L"민수", { L"잠깐, 운동화 끈 좀 묶고!\n아까는 공 대신 신발이 날아갔어.",
			L"저 골대 뒤까지 날아갔다니까.\n애들이 그것도 한 골로 쳐 줬어." } },
		{ L"동혁", { L"지금 삼 대 삼이야. 한 골만 더 넣으면 돼.\n너도 우리 편 할래?",
			L"아, 저기 문방구 쪽에서 엄마가 보이면\n나한테 얼른 신호 좀 줘!" } },
		{ nullptr, {} },
		{ L"태호", { L"공에 내 이름 써 놓은 거 보여?\n어제 다른 반 애들이 들고 갈 뻔했거든.",
			L"근데 어쩌지? 비 오니까 다 지워졌어.\n이번엔 유성 매직으로 써야겠다." } },
		{ L"성진", { L"나 오늘 일기 당번인데 큰일 났다.\n축구 점수를 중간부터 까먹었어.",
			L"그냥 ‘우리 반이 열심히 뛰었다’고 쓸까?\n그건 확실하잖아." } },
		{ L"은지", { L"저기 공 차는 애들 좀 봐.\n아까부터 마지막 한 골이래.",
			L"난 끝나면 같이 떡볶이 먹으려고 기다렸지.\n이러다 아주머니가 다 파시겠어." } },
		{ L"김 아저씨", { L"논두렁에 발 디딜 땐 조심해라.\n올챙이들이 이제 막 뒷다리가 났어.",
			L"밤에 창문 열어 봐. 며칠만 지나면\n저 녀석들이 한꺼번에 노래할 거다." } },
		{ L"기철", { L"나 백 원짜리 딱 하나 남았어.\n이번 판엔 꼭 끝까지 가야 하는데.",
			L"저 빨간 단추는 살짝 눌러야 잘 먹어.\n세게 치면 아저씨한테 또 혼난다." } },
		{ L"용수", { L"저기 일 등 옆에 적힌 ‘YS’ 보이지?\n그게 바로 나야!",
			L"어제 동생이 전원 스위치를 내렸거든.\n오늘 아침에 다시 세운 기록이야." } },
		{ L"수진", { L"엄마가 심부름으로 두부 사 오랬는데…\n아, 맞다! 콩나물도 한 봉지!",
			L"까먹을까 봐 손바닥에 써 놨거든.\n땀이 나서 반은 지워졌네." } },
		{ L"박 아저씨", { L"저 버스 타려고? 문 앞에 서서\n위쪽으로 한 걸음 가면 옆 마을이란다.",
			L"기사 양반이 내 동창이야.\n탈 때 인사하면 좋은 자리 알려 줄 거다." } },
		{ L"재현", { L"다리 밑에서 피라미가 반짝거리는 거 봤어?\n꼭 은박지 조각 같더라.",
			L"어항까지 들고 왔는데 한 마리도 못 잡았어.\n그래도 구경은 실컷 했지." } },
		{ L"미영", { L"종이배 하나 접어 줄까?\n다 쓴 연습장이 아직 이만큼 남았어.",
			L"어제 띄운 건 다리 아래로 쏙 들어갔어.\n지금쯤 바다까지 갔으려나?" } },
		{ L"최 아저씨", { L"오늘 장에서 수박을 하나 골랐는데\n두드리는 족족 다 다른 소리가 나더구나.",
			L"결국 제일 무거운 놈으로 샀지.\n집에 가는 길이 이렇게 멀었나 싶다." } },
		{ L"상우", { L"내 딱지 못 봤어? 파란 우유갑으로 접은 거.\n바람에 휙 날아가 버렸어.",
			L"찾으면 뒤집어 봐. 별이 세 개 그려져 있어.\n우리 형한테 딴 거라 꼭 찾아야 돼." } },
		{ L"정호", { L"문방구에서 뽑기 했는데 또 꽝이야.\n이제 딱 한 장만 더 뽑으면 될 것 같은데.",
			L"아냐, 참아야지. 남은 돈은 버스비거든.\n걸어가다간 만화 시작하겠어." } },
		{ L"선희", { L"우리 집에 새 카세트가 생겼어.\n라디오에서 좋아하는 노래가 나오면 녹음해.",
			L"근데 노래가 끝날 때마다 아빠가 꼭 물어봐.\n‘선희야, 밥 먹었니?’ 그것까지 다 녹음돼." } },

		// School IDs in Resources/Data/Maps.txt. 1F, then 2F.
		{ L"한미진 선생님", { L"하리야, 화단에 봉숭아 봤니?\n어제까지만 해도 꽃망울이었는데.",
			L"내일은 손톱에 물을 들여 볼 거야.\n집에 백반이 있으면 한 꼬집만 가져오렴." } },
		{ L"박영수 선생님", { L"이런, 등사기 손잡이를 거꾸로 돌렸네.\n선생님 손가락이 온통 보라색이야.",
			L"갓 뽑은 가정통신문은 한 장씩 떼어 가렴.\n지난번엔 한 집에 다섯 장이 갔다더라." } },
		{ L"양호 선생님", { L"어쩐 일로 왔니? 운동장에서 넘어졌어?\n아니면 시원한 보리차 생각이 났니?",
			L"저기 앉아서 땀 좀 식히고 가렴.\n네가 좋아하는 그 꽃무늬 컵에 따라 줄게." } },
		{ L"경수", { L"선생님이 오늘 일기장 걷으래.\n근데 내 것만 가방에 없는 거 있지?",
			L"아침에 분명히 챙겼는데… 잠깐만.\n이거 내 동생 그림일기잖아!" } },
		{ L"소라", { L"내 짝이랑 지우개로 금을 그었거든.\n여기서부터 여기까지가 내 자리야.",
			L"근데 짝이 자꾸 넘어와도 봐주고 있어.\n걔가 색연필을 스물네 자루나 갖고 왔어." } },
		{ L"지영", { L"쉬는 시간에 고무줄놀이 할래?\n오늘은 내가 양쪽 끝을 묶어 왔어.",
			L"우리 두 명이어도 돼.\n한쪽은 운동장 느티나무가 잡아 주거든." } },
		{ L"대호", { L"저기 신발장에 내 실내화가 두 켤레야.\n둘 다 뒤에 ‘김대호’라고 적혀 있어.",
			L"옆 반에도 김대호가 있대!\n발이 더 큰 쪽이 어느 반일까?" } },
		{ L"현우", { L"저 금색 컵에 내 얼굴 비치는 거 봐.\n코가 이만큼 길어진다!",
			L"어제는 교장 선생님도 해 보셨어.\n나랑 눈이 마주쳐서 둘 다 웃었지." } },

		{ L"이정훈 선생님", { L"이번 여름 방학엔 뭘 관찰할 거니?\n선생님은 운동장 매미를 세어 보려고.",
			L"그런데 한 마리가 울기 시작하면 말이야,\n온 동네가 따라 울어서 꼭 헷갈려." } },
		{ L"음악 선생님", { L"복도까지 피아노 소리가 들렸니?\n오늘은 네 박자에 맞춰 걸어 볼까?",
			L"하나, 둘, 셋, 넷. 잘하는구나!\n마지막 박자에만 손뼉을 짝 쳐 보렴." } },
		{ L"승민", { L"공룡 책을 빌리려고 한참 기다렸어.\n오늘 드디어 내 차례야.",
			L"뒤에 대출 카드 좀 봐.\n우리 형이 칠 년 전에 빌려 갔네!" } },
		{ L"보람", { L"쉿, 이 책 안에 네잎클로버가 있어.\n누가 책갈피로 끼워 놨나 봐.",
			L"나도 그대로 두려고.\n다음에 읽는 사람도 운이 좋아야지." } },
		{ L"재욱", { L"우리 반은 창문을 열면 공이 보여.\n축구하는 애들보다 내가 점수를 잘 알아.",
			L"아까 한 골 들어갔을 때 나도 모르게\n손을 번쩍 들었다가 산수 문제를 풀었어." } },
		{ L"나리", { L"나 이번 학예회 때 소고 맡았어.\n근데 자꾸 내가 한 박자 빨라.",
			L"그래서 선생님 발끝만 보고 있어.\n구두가 까딱하면 그때 딱!" } },
		{ L"유진", { L"계단 시계가 우리 집보다 오 분 느려.\n아침마다 여기 오면 시간이 남는다?",
			L"아빠가 어제 시계를 맞추시더니\n오늘은 그 오 분이 사라졌어." } },
		{ L"태수", { L"저 게시판에 붙은 그림 중에\n하늘이 전부 노란 거, 내가 그렸어.",
			L"파란 물감인 줄 알고 짰는데 노랑이더라.\n제목은 ‘저녁놀’로 바꿨어." } },
		{ L"오락실 아저씨", { L"하리 왔구나. 한 판에 백 원이야.\n기철이는 저 자리에 딱 붙어 버렸네.",
			L"아까 용수가 일 등을 하더니 말이야,\n저기 ‘YS’가 자기라고 세 번이나 알려 주더라." } },

		// Local shopkeepers and households, IDs 36 through 46.
		{ L"문방구 아주머니", { L"하리야, 오늘은 달고나 뽑기판에\n왕별이 딱 하나 남았단다.",
			L"정호가 아까 한참을 들여다보더니\n버스비는 꼭 쥐고 가더라." } },
		{ L"이발사 아저씨", { L"어이쿠, 앞머리가 눈을 찌르겠네.\n딱 요만큼만 다듬어 줄까?",
			L"네 아버지도 어릴 땐 저 의자에 앉아서\n발이 안 닿는다고 발장구를 쳤어." } },
		{ L"순자 이모", { L"하리야, 네 치마에 달렸던 단추 맞지?\n골목에서 주워서 여기 뒀단다.",
			L"실도 같은 색이 있어.\n바늘에 실 꿰는 동안만 가만있어 봐." } },
		{ L"꽃마당 할머니", { L"저 빨간 꽃은 작년 여름에 네가\n꺾어다 준 가지에서 핀 거란다.",
			L"한 뼘만 잘라서 물에 담가 두렴.\n하얀 뿌리가 나면 그때 흙에 심고." } },
		{ L"선희 아빠", { L"라디오에서 좋아하는 노래가 나오면\n선희가 여기 빨간 단추를 누르거든.",
			L"어제 그걸 틀어 보니 내 목소리만 나와.\n‘선희야, 밥 먹었니?’ 하고 말이야." } },
		{ L"준호 동생 준영", { L"형이 매미 껍질을 일곱 개나 줬어.\n책상에 늘어놓으니까 꼭 합창단 같지?",
			L"근데 한 마리는 다리가 딱 한 짝 모자라.\n찾으면 풀로 붙여 줄 거야." } },
		{ L"바둑 할아버지", { L"이리 와서 흰 돌을 하나 놔 보렴.\n내가 한 수 물러 줄 테니.",
			L"어이쿠, 거기다 놓으면 내가 지는데.\n그럼 한 수 물러 줄 사람은 너구나." } },
		{ L"사진사 누나", { L"학교 운동회 사진이 나왔어.\n여기 맨 앞에 달리는 애가 너지?",
			L"결승선에 도착하기도 전에 웃더라.\n그 사진은 한 장 더 뽑아 뒀어." } },
		{ L"김씨 아주머니", { L"수박 식히려고 찬물에 담가 놨다.\n다들 논에서 돌아오면 같이 먹자.",
			L"씨는 종지에 모아 두렴. 작년에 심은 게\n올해 저렇게 큰 수박이 됐단다." } },
		{ L"미영이 언니", { L"개울을 그리려고 파란 물감을 다 짰는데\n가서 보니 물빛이 온통 초록이더라.",
			L"미영이가 띄운 종이배도 그려 넣었어.\n저기 나무 그늘 아래 조그만 게 보여?" } },
		{ L"재현이 형", { L"우리 집 어항에서 제일 큰 놈 말이야.\n재현이가 피라미라고 데려온 거야.",
			L"저렇게 빨간 꼬리를 달고 있는데도\n아직 피라미라고 우긴다니까." } },
	};
	static_assert(_countof(Lines) == VillageMap::FirstNeighborResident + VillageMap::NeighborCount);

	bool HasLines(uint32 id)
	{
		return id < _countof(Lines) && Lines[id].name;
	}

	void SendRequest(uint32 id, bool close)
	{
		Protocol::C_ResidentTalk request;
		request.set_resident_id(id);
		request.set_close(close);
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_ResidentTalk));
	}

	constexpr COLORREF Ink = RGB(61, 33, 25);
	constexpr COLORREF Cream = RGB(255, 236, 192);

	void Label(HDC dc, RECT box, const wchar_t* text, int size, COLORREF color, UINT format)
	{
		auto font = ::CreateFontW(-size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, HANGUL_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
		auto old = ::SelectObject(dc, font);
		::SetTextColor(dc, color);
		::DrawTextW(dc, text, -1, &box, format | DT_NOPREFIX);
		::SelectObject(dc, old);
		::DeleteObject(font);
	}

	void DrawPanel(HDC dc, TownResident& resident, int page)
	{
		auto* box = GET(ResMgr)->GetSprite(L"MsgBox");
		const auto& line = Lines[resident.GetId()];
		constexpr int x = (GWinSizeX - 640) / 2;
		// In interiors the camera stops at the lower wall. Keep both speakers in view.
		auto* hero = GET(SceneMgr)->GetMyPlayer();
		const bool nearBottom = hero && VillageMap::IsInterior(hero->info.map_id()) &&
			(std::max)(hero->GetPos().y, resident.GetPos().y) - GET(SceneMgr)->GetCameraPos().y > 70.f;
		const int y = nearBottom ? 110 : GWinSizeY - 210;
		auto draw = [dc](Sprite* sprite, int left, int top) {
			const auto pos = sprite->GetPos(), size = sprite->GetSize();
			const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(dc, left, top, size.x * 2, size.y * 2, sprite->GetDC(), pos.x, pos.y, size.x, size.y, blend);
		};
		::SetStretchBltMode(dc, COLORONCOLOR);
		draw(box, x, y);
		draw(resident.Portrait(), x + 38, y + 33);
		constexpr auto centered = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
		Label(dc, { x+36,y+1,x+197,y+25 }, line.name, 16, Ink, centered);
		Label(dc, { x+128,y+53,x+615,y+127 }, line.pages[page], 19, Ink, DT_LEFT);
		Label(dc, { x+128,y+133,x+278,y+161 }, L"Esc  대화 종료", 14, RGB(130,85,59), DT_SINGLELINE | DT_VCENTER);
		Label(dc, { x+350,y+133,x+554,y+161 }, page == 0 ? L"Space  다음" : L"Space  마치기",
			16, Ink, DT_SINGLELINE | DT_RIGHT | DT_VCENTER);
	}
}

void ResidentDialogue::Start(TownResident& speaker)
{
	if (!HasLines(speaker.GetId()))
		return;
	_speaker = &speaker;
	_page = 0;
	_notice = nullptr;
	// Seated residents have no server patrol to pause.
	_pending = !speaker.IsSeated();
	if (_pending)
	{
		_deadline = ::GetTickCount64() + 3000;
		SendRequest(speaker.GetId(), false);
	}
}

void ResidentDialogue::OnReply(const Protocol::S_ResidentTalk& reply)
{
	if (!_speaker || _speaker->GetId() != reply.resident_id() || _speaker->IsSeated())
		return;
	if (!reply.active())
	{
		Notice(reply.busy() ? L"지금은 다른 사람과 이야기하고 있어요." :
			_pending ? L"조금 더 가까이 다가가세요." : L"대화를 마쳤습니다.");
		return;
	}
	_pending = false;
}

void ResidentDialogue::Notice(const wchar_t* text)
{
	_speaker = nullptr;
	_notice = text;
	_deadline = ::GetTickCount64() + 1500;
}

void ResidentDialogue::Close()
{
	if (_speaker && !_speaker->IsSeated())
		SendRequest(_speaker->GetId(), true);
	_speaker = nullptr;
	_notice = nullptr;
}

void ResidentDialogue::Update()
{
	auto* input = GET(InputMgr);
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.hp() <= 0 || player->info.state() == DEAD ||
		input->GetButtonDown(KeyType::Esc))
		Close();
	else if (_pending)
	{
		if (::GetTickCount64() >= _deadline)
		{
			Close();
			Notice(L"대화 요청에 응답이 없어요.");
		}
	}
	else if (input->GetButtonDown(KeyType::SpaceBar) && ++_page == 2)
		Close();
}

void ResidentDialogue::Render(HDC dc, TownResident* nearby, bool shop) const
{
	if (nearby && !HasLines(nearby->GetId()))
		nearby = nullptr;
	const bool notice = _notice && ::GetTickCount64() < _deadline;
	if (!_speaker && !notice && !nearby && !shop)
		return;

	const int saved = ::SaveDC(dc);
	::SetBkMode(dc, TRANSPARENT);
	::SetTextAlign(dc, TA_LEFT | TA_TOP);
	if (IsTalking())
		DrawPanel(dc, *_speaker, _page);
	else
	{
		constexpr int cx = GWinSizeX/2, cy = QuickSlots::HintY;
		const int half = notice ? 172 : 124;
		Utils::DrawRectAlpha(dc, { float(cx),float(cy) }, half*2, 34, RGB(34,30,40), 224);
		constexpr auto centered = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
		if (notice || _speaker)
			Label(dc, { cx-half,cy-17,cx+half,cy+17 }, notice ? _notice : L"말을 거는 중…", 16, Cream, centered);
		else
		{
			Utils::DrawRectColored(dc, { float(cx-83), float(cy) }, 60, 24, Cream);
			Label(dc, { cx-113,cy-12,cx-53,cy+12 }, L"Space", 15, Ink, centered);
			const wstring_view name = shop ? L"상점 주인" : Lines[nearby->GetId()].name;
			const bool finalConsonant = (name.back() - L'가') % 28 != 0;
			const auto prompt = std::format(L"{}{} 대화", name, finalConsonant ? L"과" : L"와");
			Label(dc, { cx-47,cy-16,cx+119,cy+16 }, prompt.c_str(), 16, Cream, centered);
		}
	}

	// The bubble identifies the selected person even in a crowd.
	auto* marked = _speaker ? _speaker : nearby;
	if (marked && !notice)
	{
		const auto pos = marked->GetPos(), camera = GET(SceneMgr)->GetCameraPos();
		// Below the player, an overhead bubble would cover the player's face.
		const auto hero = GET(SceneMgr)->GetMyPlayer()->GetPos();
		const bool beside = !marked->IsSeated() && pos.y > hero.y && abs(pos.x - hero.x) < 31.f;
		const int side = pos.x < hero.x ? -1 : 1;
		// Leave the price board above the arcade operator readable.
		const bool booth = marked->GetId() == VillageMap::ArcadeOwnerId;
		const int x = int(pos.x) - int(camera.x) + GWinSizeX/2 + (booth ? -30 : beside ? side*28 : 0);
		const int y = int(pos.y) - int(camera.y) + GWinSizeY/2 - (booth || beside ? 34 : marked->BubbleHeight());
		auto fill = [&](int dx, int dy, int w, int h, COLORREF color) {
			RECT rect{ x+dx,y+dy,x+dx+w,y+dy+h };
			::SetDCBrushColor(dc, color);
			::FillRect(dc, &rect, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
		};
		fill(-11,-6,22,13,Ink);
		fill(-9,-8,18,17,Ink);
		const int tail = beside ? -side*7 : 0;
		fill(tail-3,8,6,3,Ink);
		fill(tail-(beside ? side : 0)-2,11,4,2,Ink);
		fill(-10,-5,20,11,Cream);
		fill(-8,-7,16,15,Cream);
		fill(tail-2,8,4,2,Cream);
		fill(tail-1,10,2,2,Cream);
		for (int i : { -5,0,5 }) fill(i-1,-1,3,3,Ink);
	}
	::RestoreDC(dc, saved);
}
