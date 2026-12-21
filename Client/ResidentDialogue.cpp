#include "pch.h"
#include "PlayerArt.h"
#include "QuickSlots.h"
#include "ResidentDialogue.h"
#include "TownResident.h"
#include "../Common/ResidentHomes.h"
#include "../Common/DayClock.h"
#include "InputMgr.h"
#include "MyPlayer.h"
#include "SceneMgr.h"
#include "ResMgr.h"
#include "Sprite.h"

namespace
{
	using Pages = std::array<const wchar_t*, 2>;

	struct Conversation
	{
		const wchar_t* name;
		Pages pages;
		Pages home{};
		Pages storm{};
		const wchar_t* hariName = nullptr;

		const wchar_t* SpeakerName() const
		{
			return hariName && PlayerArt::Selected() == Protocol::CHARACTER_HARI ? hariName : name;
		}
	};

	// Placement order in neuti95_people.txt. Keep the empty slot for the ball.
	constexpr Conversation Lines[] = {
		{ L"준호", { L"야, 너도 매미 소리 들었어?\n저기 평상에 앉으니까 딱 멈추더라.",
			L"아침에 여기서 매미 껍질만 일곱 개 찾았어.\n이따 학교 갈 때 하나 줄까?" },
			{ L"매미 껍질 일곱 개, 준영이한테 줬어.", L"자기 전에 일곱 마리한테 다 인사하더라.\n나한텐 한 번도 안 하면서!" },
			{ L"천둥만 치면 준영이가 내 손을 잡아.\n자긴 하나도 안 무섭대.",
			  L"그럼 왜 잡냐고 물어봤더니…\n형이 무서울까 봐 그런대." } },
		{ L"느티나무 할머니", { L"아이고, 이리 와서 땀 좀 식혀라.\n여긴 해가 기울 때까지 그늘이란다.",
			L"네 엄마도 요만할 땐 여기서 놀았지.\n고무줄만 잡았다 하면 저녁밥도 잊고 말이야." },
			{ L"{} 왔구나. 찬 보리차 한 잔 할래?", L"평상에 부채를 두고 왔나 했더니\n글쎄, 아까부터 이 손에 들고 있었네." },
			{ L"{}야, 비가 옆으로 들이치더구나.\n이리 와서 머리부터 닦자.",
			  L"네 엄마도 비 맞고 온 날은 꼭 이렇게\n수건 속에서 눈만 빼꼼 내밀었지." } },
		{ L"민수", { L"잠깐, 운동화 끈 좀 묶고!\n아까는 공 대신 신발이 날아갔어.",
			L"저 골대 뒤까지 날아갔다니까.\n애들이 그것도 한 골로 쳐 줬어." },
			{ L"운동화 끈을 두 번이나 묶었더니\n벗는 데 한참 걸렸어.", L"내일은 그냥 끈 없는 걸 신고 갈까 봐." },
			{ L"비가 얼마나 쏟아졌는지 몰라.\n운동화 안에 물이 이만큼 찼어.",
			  L"왼발은 뽁, 오른발은 찍.\n박자 맞춰서 집까지 왔다니까." } },
		{ L"동혁", { L"지금 삼 대 삼이야. 한 골만 더 넣으면 돼.\n너도 우리 편 할래?",
			L"아, 저기 문방구 쪽에서 엄마가 보이면\n나한테 얼른 신호 좀 줘!" },
			{ L"대문 앞까지 와서도 누가 이겼는지\n애들끼리 한참 따졌어.", L"내일 한 골만 더 넣으면 된다니까!" },
			{ L"내가 슛을 딱 했는데 천둥이 쾅!\n애들이 죄다 하늘만 봤어.",
			  L"너 혹시 그때 골대 쪽 보고 있었어?\n한 명만 봤어도 사 대 삼인데…" } },
		{ nullptr, {} },
		{ L"태호", { L"공에 내 이름 써 놓은 거 보여?\n어제 다른 반 애들이 들고 갈 뻔했거든.",
			L"근데 어쩌지? 비 오니까 다 지워졌어.\n이번엔 유성 매직으로 써야겠다." },
			{ L"공 씻어서 말려 놨어.\n이번엔 유성 매직으로 이름도 썼다?", L"아직 마르지도 않았는데 안았다가\n배꼽 옆에도 ‘태호’가 찍혔어." },
			{ L"공에 묻은 빗물을 다 닦았는데도\n자꾸 한 방울씩 뚝뚝 떨어져.",
			  L"어쩐지 고개를 들면 멎더라.\n내 앞머리에서 떨어지는 거였어!" } },
		{ L"성진", { L"나 오늘 일기 당번인데 큰일 났다.\n축구 점수를 중간부터 까먹었어.",
			L"그냥 ‘우리 반이 열심히 뛰었다’고 쓸까?\n그건 확실하잖아." },
			{ L"방금 일기 다 썼어. 읽어 줄까?", L"‘오늘은 신발이 한 골 넣었다.’\n민수가 보면 또 웃을걸?" },
			{ L"일기장에 날씨 그리는 칸 있잖아.\n빗줄기를 그리다 칸을 넘었어.",
			  L"선생님이 비가 얼마나 왔냐고 하시면\n두 줄 밑까지 왔다고 해야지." } },
		{ L"은지", { L"저기 공 차는 애들 좀 봐.\n아까부터 마지막 한 골이래.",
			L"난 끝나면 같이 떡볶이 먹으려고 기다렸지.\n이러다 아주머니가 다 파시겠어." },
			{ L"떡볶이집 문 닫기 전에 겨우 갔어.", L"떡은 다 팔리고 어묵만 남았는데\n아주머니가 국물을 이만큼이나 주셨어." },
			{ L"떡볶이집 천막에 비가 후두둑 쏟아져서\n아주머니 말씀이 하나도 안 들렸어.",
			  L"몇 인분이냐고 손가락으로 물으신 건데\n난 반가워서 양손을 다 흔들었잖아!" } },
		{ L"김 아저씨", { L"논두렁에 발 디딜 땐 조심해라.\n올챙이들이 이제 막 뒷다리가 났어.",
			L"밤에 창문 열어 봐. 며칠만 지나면\n저 녀석들이 한꺼번에 노래할 거다." },
			{ L"{}야, 잠깐 귀 기울여 봐.\n논에서 개구리 우는 소리 들리니?", L"한 녀석이 쉬면 바로 옆 녀석이 받아.\n참 신기하지?" },
			{ L"비가 억수로 와서 논에 물이 금방 차더라.\n물꼬를 좀 터 놓고 왔지.",
			  L"우산 접을 때 보니 청개구리 한 놈이\n나보다 먼저 집에 들어와 있더구나." } },
		{ L"기철", { L"나 백 원짜리 딱 하나 남았어.\n이번 판엔 꼭 끝까지 가야 하는데.",
			L"저 빨간 단추는 살짝 눌러야 잘 먹어.\n세게 치면 아저씨한테 또 혼난다." } },
		{ L"용수", { L"저기 일 등 옆에 적힌 ‘YS’ 보이지?\n그게 바로 나야!",
			L"어제 동생이 전원 스위치를 내렸거든.\n오늘 아침에 다시 세운 기록이야." },
			{ L"종이에 오락기 단추를 그려서\n손가락 연습 좀 해 봤어.", L"근데 이건 질 때마다\n내가 점수를 지워야 돼." },
			{ L"번쩍하면 점프, 천둥 치면 주먹!\n집에서도 오락 연습이 돼.",
			  L"근데 천둥이 한참 뒤에 올 때 있지?\n그럼 벌써 한 대 맞은 거야." } },
		{ L"수진", { L"엄마가 심부름으로 두부 사 오랬는데…\n아, 맞다! 콩나물도 한 봉지!",
			L"까먹을까 봐 손바닥에 써 놨거든.\n땀이 나서 반은 지워졌네." },
			{ L"두부랑 콩나물, 둘 다 사 왔어!", L"손바닥에 쓴 건 아직도 안 지워져.\n비누로 세 번이나 씻었는데." },
			{ L"두부랑 콩나물은 하나도 안 젖었어.\n우산 한가운데에 꼭 들고 왔거든.",
			  L"근데 엄마가 날 보자마자 그러시는 거야.\n‘너는 누구한테 우산을 씌워 줬니?’" } },
		{ L"박 아저씨", { L"절벽마을 가니? 정류장을 지나서\n오른쪽으로 쭉 가면 숲이 나와.",
			L"개울 건너 북쪽 밭길로 올라가렴.\n동쪽 다리를 건너면 마을이 보일 거야." },
			{ L"밤에 숲길을 걸을 땐 조심하렴.\n개울 옆 돌이 미끄럽거든.", L"날 밝으면 밭으로 가는 길에\n나랑 같이 건너자꾸나." },
			{ L"이 빗속에 버스가 한참 안 오길래\n정류장에 서 있던 애들을 데려다줬단다.",
			  L"내 우산 하나에 셋이 쏙 들어가더구나.\n내 어깨만 양쪽 다 젖었지 뭐냐." } },
		{ L"재현", { L"다리 밑에서 피라미가 반짝거리는 거 봤어?\n꼭 은박지 조각 같더라.",
			L"어항까지 들고 왔는데 한 마리도 못 잡았어.\n그래도 구경은 실컷 했지." },
			{ L"어항 앞에 손가락 좀 대 봐.\n얘가 따라오는 거 보이지?", L"형은 먹이 주는 줄 아는 거래.\n근데 내 손가락은 왜 안 따라오지?" },
			{ L"빗방울이 창문을 통통 두드릴 때마다\n어항 속 피라미가 이쪽으로 와.",
			  L"내가 밥 줄 때 유리를 딱 저렇게 두드려.\n쟤 오늘 몇 끼나 먹을 생각이지?" } },
		{ L"미영", { L"종이배 하나 접어 줄까?\n다 쓴 연습장이 아직 이만큼 남았어.",
			L"어제 띄운 건 다리 아래로 쏙 들어갔어.\n지금쯤 바다까지 갔으려나?" },
			{ L"오늘은 색종이로 배를 접었어.\n언니 그림이랑 똑같은 노란색으로.", L"내일 개울에 띄우면 다리 건너편에서\n네가 좀 받아 줄래?" },
			{ L"이 비에 그냥 띄우면 금방 가라앉겠지?\n그래서 종이배에 지붕을 얹었어.",
			  L"나도 요만해져서 저 안에 들어가 보고 싶어.\n지붕에 비 오는 소리, 엄청 크겠지?" } },
		{ L"최 아저씨", { L"오늘 장에서 수박을 하나 골랐는데\n두드리는 족족 다 다른 소리가 나더구나.",
			L"결국 제일 무거운 놈으로 샀지.\n집에 가는 길이 이렇게 멀었나 싶다." },
			{ L"아이고, 수박 한 통 들고 왔더니\n아직도 팔이 얼얼하네.", L"그래도 쩍 갈라 보니 속이 새빨갛더구나.\n{} 것도 한 조각 남겨 뒀다." },
			{ L"장바구니 위에 신문지를 덮고 왔더니\n빗물에 잉크가 다 번졌구나.",
			  L"허허, 이 사과 좀 보렴.\n껍질에 어제 야구 점수가 찍혔어." } },
		{ L"상우", { L"내 딱지 못 봤어? 파란 우유갑으로 접은 거.\n바람에 휙 날아가 버렸어.",
			L"찾으면 뒤집어 봐. 별이 세 개 그려져 있어.\n우리 형한테 딴 거라 꼭 찾아야 돼." },
			{ L"내 파란 딱지 찾았어!\n현관에서 신발을 벗는데 툭 떨어지더라.", L"바짓단에 끼어 있었나 봐.\n온 동네를 같이 돌아다닌 거지." },
			{ L"비 맞은 딱지들을 방바닥에 다 펴 놨어.\n파란 우유갑 딱지만 멀쩡해.",
			  L"우유도 안 새던 거잖아.\n이럴 때 쓸 줄 알았다니까!" } },
		{ L"정호", { L"문방구에서 뽑기 했는데 또 꽝이야.\n이제 딱 한 장만 더 뽑으면 될 것 같은데.",
			L"아냐, 참아야지. 남은 돈은 버스비거든.\n걸어가다간 만화 시작하겠어." },
			{ L"뽑기 한 번 더 할 뻔했는데 꾹 참았어.", L"덕분에 만화 첫 노래부터 들었지.\n내가 제일 좋아하는 부분이거든." },
			{ L"비가 쏟아져서 버스를 타고 왔는데\n창문에 김이 하얗게 낀 거야.",
			  L"손가락으로 만화 주인공 그리다가\n우리 집을 두 정거장이나 지나쳤어." } },
		{ L"선희", { L"우리 집에 새 카세트가 생겼어.\n라디오에서 좋아하는 노래가 나오면 녹음해.",
			L"근데 노래가 끝날 때마다 아빠가 꼭 물어봐.\n‘선희야, 밥 먹었니?’ 그것까지 다 녹음돼." },
			{ L"이 테이프 뒤로 좀 감아 봐.\n아빠 목소리도 녹음돼 있어.", L"지우려고 했는데 그냥 두려고.\n이제 노래 끝나면 그 말이 기다려져." },
			{ L"쉿, 지금 처마에 떨어지는 빗소리를\n카세트에 녹음하고 있어.",
			  L"아빠가 또 ‘밥 먹었니?’ 하실까 봐\n미리 밥 두 그릇이나 먹었어." } },

		// School IDs in Resources/Data/Maps.txt. 1F, then 2F.
		{ L"한미진 선생님", { L"{}야, 화단에 봉숭아 봤니?\n어제까지만 해도 꽃망울이었는데.",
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
		{ L"오락실 아저씨", { L"{} 왔구나. 한 판에 백 원이야.\n기철이는 저 자리에 딱 붙어 버렸네.",
			L"아까 용수가 일 등을 하더니 말이야,\n저기 ‘YS’가 자기라고 세 번이나 알려 주더라." } },

		// Local shopkeepers and households, IDs 36 through 46.
		{ L"문방구 아주머니", { L"{}야, 오늘은 달고나 뽑기판에\n왕별이 딱 하나 남았단다.",
			L"정호가 아까 한참을 들여다보더니\n버스비는 꼭 쥐고 가더라." } },
		{ L"이발사 아저씨", { L"어이쿠, 앞머리가 눈을 찌르겠네.\n딱 요만큼만 다듬어 줄까?",
			L"네 아버지도 어릴 땐 저 의자에 앉아서\n발이 안 닿는다고 발장구를 쳤어." } },
		{ L"순자 이모", { L"{}야, 네 {}에 달렸던 단추 맞지?\n골목에서 주워서 여기 뒀단다.",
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
			L"결승선에 도착하기도 전에 웃더라.\n그 사진은 한 장 더 뽑아 뒀어." }, {}, {}, L"사진사 언니" },
		{ L"김씨 아주머니", { L"수박 식히려고 찬물에 담가 놨다.\n다들 논에서 돌아오면 같이 먹자.",
			L"씨는 종지에 모아 두렴. 작년에 심은 게\n올해 저렇게 큰 수박이 됐단다." } },
		{ L"미영이 누나", { L"개울을 그리려고 파란 물감을 다 짰는데\n가서 보니 물빛이 온통 초록이더라.",
			L"미영이가 띄운 종이배도 그려 넣었어.\n저기 나무 그늘 아래 조그만 게 보여?" }, {}, {}, L"미영이 언니" },
		{ L"재현이 형", { L"우리 집 어항에서 제일 큰 놈 말이야.\n재현이가 피라미라고 데려온 거야.",
			L"저렇게 빨간 꼬리를 달고 있는데도\n아직 피라미라고 우긴다니까." } },

		// Hill village patrols, in dialogue ID order (47..62).
		{ L"만복 아저씨", { L"숲에서 왔니? 다리 건너 파란 지붕 집을\n끼고 돌면 첫 계단이 나온다.",
			L"올라가다 숨이 차면 뒤를 한번 봐.\n건너온 다리가 성냥갑만 해질 거야." },
			{ L"어휴, 오늘도 계단을 몇 번이나\n오르내렸는지 모르겠네.", L"이렇게 집에 와서 발 쭉 뻗을 때가\n하루 중에 제일 좋단다." },
			{ L"비가 이만큼 오니 계단이 죄다 폭포구나.\n맨 아래 칸엔 웅덩이까지 생겼어.",
			  L"껑충 뛰어넘긴 했지.\n근데 건너편도 웅덩이더구나." } },
		{ L"연희 엄마", { L"빨래 걷으러 나왔다가 강바람이 좋아서\n벌써 골목을 두 바퀴나 돌았네.",
			L"집에 가면 딸애가 또 그럴 거야.\n엄마, 수건에서 햇볕 냄새 나!" },
			{ L"연희가 수건을 꼭 안고 안 놔주네.", L"햇볕 냄새가 달아나기 전에\n베개에 깔고 잘 거래." },
			{ L"빗줄기가 굵어지자마자 연희가\n제일 먼저 수건부터 걷어 왔단다.",
			  L"기특해서 머리 좀 닦아 주려고 봤더니\n제 인형들이 수건을 한 장씩 덮고 있네." } },
		{ L"동규", { L"맨 아래부터 계단을 세고 있어.\n근데 저 수도만 지나면 꼭 까먹어.",
			L"거기서 물 마시고 나면 말이야,\n몇 개 셌는지 생각이 안 나거든." },
			{ L"망원경으로 달을 보다가\n계단 세는 좋은 방법이 생각났어.", L"열 칸마다 주머니에 돌을 하나 넣는 거야.\n내일은 주머니 큰 바지 입어야지!" },
			{ L"번쩍하면 천둥 칠 때까지 세는 거야.\n자, 하나, 두… 벌써 쾅이네!",
			  L"계단은 어디까지 셌는지 맨날 까먹는데\n이건 셋까지 갈 틈도 없어." } },
		{ L"미래", { L"우리 집 빨랫줄에 양말 하나만 걸려 있지?\n나머지 한 짝은 찾았어.",
			L"바람에 날아가서 장독 뚜껑에 앉았더라.\n꼭 흰 고양이 꼬리 같았어." },
			{ L"언니가 녹음한 노래를 들려줬는데\n첫 소절 대신 엄마 목소리가 나왔어.", L"‘미래야, 양말 찾았다!’\n아휴, 온 식구가 다 따라 해." },
			{ L"바람에 우산이 홀딱 뒤집혔어!\n그 안에 빗물이 가득 고였는데…",
			  L"언니가 창문으로 그걸 보고는\n세숫대야를 왜 들고 다니냐잖아." } },
		{ L"찬수", { L"저 타이어 밟지 않고 한 바퀴 돌면\n다음 술래는 네가 정하는 거야.",
			L"근데 다들 정글짐 위에 올라가 버렸어.\n나만 계속 술래야." },
			{ L"형이랑 등 번호를 같이 쓰기로 했어.", L"내 등엔 ‘동생’이라고 써 놨대.\n뒤가 안 보이니까 네가 한번 봐 줘." },
			{ L"비 오자마자 놀이터 애들이 다 뛰어갔어.\n아직 내가 술래인데!",
			  L"그래서 지금은 형이랑 숨바꼭질해.\n젖은 발자국이 장롱 앞에서 딱 끊겼어." } },
		{ L"정 할아버지", { L"저 나무에 매미가 딱 한 마리 붙었어.\n가만있어 봐. 지금 또 운다.",
			L"어라, 저쪽에서도 대꾸를 하네.\n오늘은 혼자 온 게 아니구먼." },
			{ L"이제 매미 소리가 뚝 그쳤구나.", L"좀 있으면 귀뚜라미가 울 거야.\n저 문지방 밑이 제 녀석 자리거든." },
			{ L"빗소리 사이로 가끔 땡, 땡 소리가 나지?\n저 처마 밑에 양은 대야를 놔뒀어.",
			  L"대야가 차면 소리가 달라진단다.\n귀만 기울여도 언제 비울지 알 수 있지." } },
		{ L"진수 형", { L"슈퍼에서 가져온 사이다야.\n이 계단만 오르면 한 상자 다 돌려.",
			L"병끼리 땡땡 소리 나지?\n골목 애들은 저 소리만 듣고도 나와." },
			{ L"사이다 한 병 남겨 뒀는데 나눠 마실래?", L"다 마시고 빈 병은 저쪽에 놓자.\n그래야 딱 여섯 병이 되거든." },
			{ L"비에 젖은 사이다 상자를 내려놨는데\n자꾸 병 부딪치는 소리가 나더라.",
			  L"알고 보니 내 이가 딱딱거리는 거였어.\n{}야, 우리 따뜻한 보리차나 마시자." }, L"진수 오빠" },
		{ L"은별", { L"이 봉투 안에 아이스케키 두 개 있어.\n동생이랑 하나씩 먹으려고.",
			L"집에 갈 때까지만 안 녹으면 되는데…\n하나씩 먹으면서 가는 게 나을까?" },
			{ L"아이스케키가 반쯤 녹았길래\n컵에 담아서 동생이랑 나눠 먹었어.", L"동생은 이게 더 맛있대.\n내일은 천천히 걸어오래." },
			{ L"동생이 천둥 소리에 깜짝 놀라길래\n이불로 조그만 집을 지어 줬어.",
			  L"지금은 날 못 들어오게 해.\n들어오려면 아이스케키를 한 개 내래." } },
		{ L"철민", { L"오락실에서 형이 내 이름으로\n가위바위보를 세 판이나 이겼대.",
			L"근데 동네 애들이 전부 봤나 봐.\n나만 보면 형은 어디 있냐고 물어." },
			{ L"형이 또 내 이름으로 일 등을 했대.", L"내일은 형 이름으로 해 보려고.\n내가 지면 둘이 비긴 셈이지?" },
			{ L"형이랑 번개 칠 때마다 가위바위보 해.\n번쩍하는 순간에 딱 내야 돼.",
			  L"형은 천둥 소리에 귀부터 막아서\n양손 다 보야. 난 가위만 내면 돼!" } },
		{ L"옥자 이모", { L"계단 옆 화분에 물 주고 오는 길이야.\n이파리 밑에 달팽이가 하나 있더라.",
			L"아침엔 맨 아랫잎에 있었는데\n점심 먹고 보니 벌써 꼭대기야." },
			{ L"아까 그 달팽이 말이야.\n화분에 붙어서 여기까지 왔네.", L"아침에 다시 옮겨 줄까 봐.\n그 조그만 게 계단은 어떻게 내려가겠니." },
			{ L"장대비에 화분 흙이 자꾸 쓸려 나가서\n처마 밑으로 하나씩 옮겨 놨어.",
			  L"맨 마지막 화분에 달팽이가 세 마리나 있네.\n얘들도 다 여기로 비를 피하러 왔나 봐." } },
		{ L"다혜", { L"할머니한테 보낼 편지야.\n우표는 내가 직접 붙였어.",
			L"편지 끝에 우리 집 오는 길도 그렸어.\n슈퍼 뒤 계단에서 한 번 꺾으면 돼." },
			{ L"할머니한테 보낼 편지에\n우리 집 약도도 그려 넣었어.", L"근데 봉투를 붙이고 나서 생각났어.\n할머니는 여기서 사셨잖아!" },
			{ L"편지 부치러 가다가 비가 쏟아져서\n품에 꼭 안고 돌아왔어.",
			  L"봉투에 쓴 주소가 조금 번졌어.\n‘할머니 댁’은 또렷한데 그걸로 될까?" } },
		{ L"방앗간 할머니", { L"어릴 땐 이 언덕에서 눈만 오면\n책가방 깔고 미끄럼을 탔단다.",
			L"그래서 가방 모서리가 다 닳았지.\n공부 많이 한 줄로들 알더구나." },
			{ L"떡쌀을 물에 담가 놨단다.\n새벽엔 방앗간에 가야지.", L"김이 모락모락 날 때 한쪽 떼어 줄 테니\n아침에 잊지 말고 오너라." },
			{ L"빗소리 들으니 어쩐지 지짐이가 당기네.\n{}야, 부침개 가장자리 좋아하니?",
			  L"너희들 오면 조그맣게 여러 장 부친다.\n그래야 바삭한 데가 많지." } },
		{ L"민재", { L"자전거 끌고 이 계단 오르는 게 힘들어서\n아래에 세워 두고 왔어.",
			L"근데 자물쇠를 손에 들고 왔네.\n아, 또 내려가야겠다." },
			{ L"자전거에 자물쇠 채우고 다시 올라왔어.", L"다리가 후들후들해.\n꿈에서도 계단 오를 것 같아." },
			{ L"자전거 안장에 비닐봉지를 씌워 놨어.\n비가 이렇게 와도 걱정 없어.",
			  L"……아, 참.\n그거 엄마가 콩나물 물 빼던 봉지인데." } },
		{ L"유경 누나", { L"저 위 난간에 서면 강이 한눈에 들어와.\n어디서부터 굽어지는지 찾아봐.",
			L"난 그림 그리러 올라왔다가\n강물만 한참 보고 내려갈 때가 많아." },
			{ L"이 색연필 좀 봐.\n오늘 강물 그리는 데 쓴 거야.", L"분홍색이 제일 짧아졌지?\n해 질 때 물빛이 꼭 그랬거든." },
			{ L"비가 퍼부으니까 강이랑 하늘이랑\n어디서 갈라지는지 통 모르겠어.",
			  L"그래서 둘 다 같은 색으로 칠했어.\n여기, 다리 하나 그으니까 이제 보이지?" }, L"유경 언니" },
		{ L"문 할아버지", { L"저 아래 다리 보이지?\n다리 놓기 전엔 나룻배를 타고 다녔어.",
			L"막배가 떠나려고 하면 언덕에서\n목청껏 불렀지. 나도 좀 태워 주시오!" },
			{ L"집에 앉아서도 옛날 나루터 쪽을 보면\n막배 떠나는 소리가 들리는 것 같아.", L"노가 물에 닿을 때마다 철썩, 철썩.\n그 소리 들으며 잠들곤 했지." },
			{ L"이런 날엔 나룻배를 매 놓고\n사공이랑 둘이 처마 밑에 앉아 있었지.",
			  L"그 양반이 어찌나 옛날얘기를 잘하던지…\n비가 좀 더 왔으면 싶을 때도 있었단다." } },
		{ L"초롱", { L"여기서 우리 집 지붕을 찾고 있어.\n엄마가 파란 것만 찾으면 된댔는데…",
			L"세어 보니까 벌써 열두 개야.\n엄마한테 한 가지 더 물어봐야겠어." },
			{ L"엄마한테 우리 집 찾는 법을 또 물어봤어.", L"파란 지붕에 파란 문이래.\n내일은 문도 세어 봐야겠어." },
			{ L"비가 오니까 우리 집 찾는 법을 알았어.\n파란 지붕만 봐서는 헷갈리잖아.",
			  L"빗물이 대문 옆 양동이에 쏙 들어가서\n통통통, 북 치는 소리가 나는 집이야!" } },

		// Hill homes, stores and arcade (63..76).
		{ L"연희", { L"내 손수건은 맨 끝에 걸린 빨간 거야.\n모서리에 내 이름도 수놓았어.",
			L"엄마 건 글씨가 반듯하거든.\n내 건 ‘희’ 자가 자꾸 옆으로 누워." } },
		{ L"동규 아빠", { L"저 망원경은 동규랑 같이 조립했단다.\n첫날엔 온 동네가 거꾸로 보였지.",
			L"어젯밤엔 달에 푹 파인 자국을 봤어.\n동규가 거기다 우리 집 이름을 붙였더라." } },
		{ L"미래 누나", { L"라디오에서 신청곡이 나올 때까지\n녹음 단추에 손을 얹고 있었어.",
			L"딱 첫 소절이 나왔는데 엄마가 말이야…\n‘미래야, 양말 찾았다!’ 그게 다 녹음됐어." }, {}, {}, L"미래 언니" },
		{ L"수경", { L"우리 엄마가 꽃에 물 주고 오라셨는데\n이 화분에만 벌써 세 번 줬어.",
			L"창가에서 두 번째랬거든.\n어느 창문인지 안 물어봤지 뭐야." } },
		{ L"진수 엄마", { L"여기 빈 병은 여섯 병씩 묶어 두면\n진수가 슈퍼 갈 때 가져간단다.",
			L"한 병이 모자라네. 아까 그 애가\n시원한 거 하나 들고 나가더라니." } },
		{ L"다혜 아빠", { L"다혜가 시골 할머니께 편지를 썼어.\n봉투에 우리 집 주소를 적어 놓고는…",
			L"답장 오기 전에 우편함부터 닦아야겠다며\n걸레를 들고 나갔지." } },
		{ L"방앗간 아저씨", { L"저 빨간 표시가 난 자루는 떡쌀이야.\n내일 새벽에 빻으러 가져갈 거란다.",
			L"시루 맨 위에 얹은 콩 한 알이\n어릴 땐 그렇게 맛있었어." } },
		{ L"윤 선생님", { L"이 책갈피 좀 볼래? 예전에 타던\n시내버스 회수권이란다.",
			L"다 읽은 줄 알았던 책인데\n여기서 내렸나 보네." } },
		{ L"찬수 형", { L"저기 걸린 10번이 내 등 번호야.\n찬수도 자기가 10번을 하겠대.",
			L"그래서 등 뒤에 작게 ‘형’이라고 썼어.\n동생 건 한 글자 더 길잖아." } },
		{ L"유경 엄마", { L"유경이가 그린 강은 매번 색이 달라.\n지난번엔 복숭아 빛깔이었지.",
			L"해 질 무렵에 저 난간까지 가 봤더니\n정말 물빛이 꼭 그렇더라." } },
		{ L"배 이발사", { L"더웠지? 선풍기 앞에 좀 앉아 있어.\n수건은 방금 삶아서 널어 뒀어.",
			L"이 동네 애들은 머리 깎으러 오면\n다들 저 의자부터 한 바퀴 돌려 봐." } },
		{ L"문방구 아주머니", { L"저 종이 뽑기는 하루에 한 번이야.\n일등은 저 맨 위에 있는 로봇이란다.",
			L"어제 일등 뽑은 애는 동생 준다고\n조그만 자동차 두 대로 바꿔 갔어." } },
		{ L"오락실 주인", { L"빈 기계 앞에서 스페이스바를 눌러 봐.\n가위바위보 한 판에 백 원이야.",
			L"세 번 이기면 이백 원이 나온다.\n동전 나오는 데 꼭 확인하고 가!" } },
		{ L"철민이 형", { L"가위바위보 할 때 동생 이름을 썼더니\n요즘 애들이 다 걔한테 도전한대.",
			L"오늘은 내 이름으로 해야지.\n잠깐만, 이 고개만 넘기고!" } },
		{ L"라디오 아저씨", { L"방금 들린 거, 비 오는 소리 같지?\n이 라디오만 틀면 우리 집에 비가 온다.",
			L"위층 창가에 갖다 놓으면 잘 나와.\n강 건너 야구 중계까지 또렷하다니까." } },
	};
	static_assert(_countof(Lines) == VillageMap::RepairmanId + 1);

	static_assert([] {
		for (uint32 id = 0; id < _countof(Lines); ++id)
		{
			if (!ResidentHomes::House(id)) continue;
			for (size_t page = 0; page < Lines[id].home.size(); ++page)
				if (!Lines[id].home[page] || !Lines[id].storm[page])
					return false;
		}
		return true;
	}());

	// Keep the street and home pages in the same season. Summer remains the
	// original script, as do all conversations without a seasonal detail.
	struct SeasonalVisit
	{
		uint32 id;
		Seasons::Season season;
		Pages street;
		Pages home;
	};

	using Seasons::Season;
	constexpr SeasonalVisit Visits[] = {
		{ 0, Season::Spring,
			{ L"{}야, 손바닥 펴 봐.\n벚꽃이 떨어질 때까지 딱 세 번만 세자.",
			  L"하나, 둘… 어? 네 머리에 앉았네.\n그것도 잡은 걸로 쳐 줄게!" },
			{ L"준영이랑 벚꽃잎을 책에 끼워 놨어.",
			  L"두꺼운 책이 좋다고 했더니\n전화번호부를 들고 왔더라." } },
		{ 0, Season::Autumn,
			{ L"노란 은행잎으로 부채를 만들고 있어.",
			  L"바람이 잘 부나 한번 부쳐 봤더니\n잎이 다 날아갔어. 한 장만 더 주울래?" },
			{ L"준영이가 내 부채에 눈을 두 개 그렸어.",
			  L"거꾸로 놓으니까 금붕어 같아.\n꼬리가 살랑살랑 움직여." } },
		{ 0, Season::Winter,
			{ L"눈 위에 찍힌 발자국 좀 봐.\n아까 여기서 한 발로 열 번이나 뛰었어.",
			  L"근데 맨 끝에 두 발 찍힌 건 비밀이다.\n준영이가 아홉 번밖에 못 뛰었거든." },
			{ L"난로 옆에 양말을 널어 놨더니\n준영이가 한 짝만 젖었냐고 묻더라.",
			  L"한 발로 뛰었다는 말은 아직 안 했어." } },
		{ 1, Season::Spring,
			{ L"아가, 이리 좀 앉아 봐라.\n볕이 꼭 아랫목 같지?",
			  L"네 엄마도 이맘때면 여기 앉아서\n꽃반지를 한 손 가득 끼곤 했지." },
			{ L"{}야, 손가락 좀 내 봐라.",
			  L"아까 네 생각이 나서 꽃반지를 엮었는데\n벌써 손이 이만큼 자랐구나." } },
		{ 1, Season::Autumn,
			{ L"저 낙엽 밟는 소리 좀 들어 보렴.",
			  L"네 엄마는 어릴 때 일부러 먼 길로 갔어.\n바스락 소리가 더 오래 나라고." },
			{ L"저기 신발 밑에 단풍잎이 따라왔구나.",
			  L"너희 엄마도 저렇게 한 장씩 주워다\n책 사이에 꼭꼭 눌러 뒀지." } },
		{ 1, Season::Winter,
			{ L"이쪽 끝에 앉으렴. 여긴 볕이 들어.\n내가 미리 눈을 쓸어 뒀단다.",
			  L"손이 시리면 이 주머니에 넣어 봐.\n방금 구운 고구마가 들어 있거든." },
			{ L"손부터 녹이고 가렴.\n저 아랫목에 고구마를 덮어 뒀다.",
			  L"어느 쪽이 더 뜨거운지 만져 보렴.\n뜨거운 쪽이 네 거야." } },
		{ 8, Season::Autumn,
			{ L"저기 논에 고개 숙인 벼가 보이니?",
			  L"참새 녀석들이 어찌나 잘 아는지\n잘 여문 데만 쏙쏙 골라 앉는다." },
			{ L"허수아비한테 내 모자를 씌워 놨어.",
			  L"근데 아까부터 모자 위에 참새 한 마리가\n떡하니 앉아서 안 내려온다." } },
		{ 8, Season::Winter,
			{ L"저 논두렁에 작은 발자국 보이니?\n들토끼가 다녀갔나 보다.",
			  L"날 밝기 전에 와서 밭을 한 바퀴 돌아.\n나보다 부지런한 녀석이야." },
			{ L"내일은 일찍 나가서 토끼를 보려고.",
			  L"새벽에 눈이 떠질까 몰라\n자명종을 머리맡에 놓고 잔다." } },
		{ 11, Season::Winter,
			{ L"엄마가 두부 사 오랬는데…\n아, 맞다! 콩나물도 한 봉지!",
			  L"손바닥에 적어 두긴 했는데\n장갑을 벗기가 너무 추워." },
			{ L"두부랑 콩나물, 둘 다 사 왔어!",
			  L"근데 장갑 한 짝을 슈퍼에 두고 왔네.\n다음엔 장갑도 적어 놔야지." } },
		{ 15, Season::Spring,
			{ L"장에서 딸기를 한 바구니 샀어.\n집 앞까지 향기가 먼저 가겠구나.",
			  L"맨 위에 딱 하나, 두 개가 붙은 녀석은\n네 몫으로 남겨 놓으마." },
			{ L"{} 왔구나. 그 딸기 좀 봐라.",
			  L"꼭 하트 모양이지?\n아까워서 못 먹고 있던 참이다." } },
		{ 15, Season::Autumn,
			{ L"단감을 깎다가 씨를 한 번 세어 봤어.",
			  L"어제 먹은 건 여섯 갠데 오늘 건 딱 하나야.\n같은 나무에서 땄는데도 그래." },
			{ L"자, {} 것도 한 쪽 남겨 놨다.",
			  L"이건 씨가 몇 개나 들었나 보자.\n없어도 섭섭해 말고!" } },
		{ 15, Season::Winter,
			{ L"장에 갔다가 귤을 한 봉지 샀단다.\n코끝이 살짝 얼얼할 만큼 시구나.",
			  L"하나는 주머니에 넣어 놨지.\n집에 닿을 때쯤 좀 달아지려나?" },
			{ L"주머니에 있던 귤, 한 쪽 먹어 볼래?",
			  L"이런, 아직 시구나.\n네가 한쪽 눈을 질끈 감는 걸 보니." } },
		{ 52, Season::Spring,
			{ L"저 나뭇가지에 까치집이 생겼어.\n어제만 해도 나뭇가지 서너 개였는데.",
			  L"이 동네서 집을 제일 빨리 짓는 목수는\n저 까치 두 마리구먼." },
			{ L"까치들이 오늘 일은 다 마쳤나 보다.",
			  L"아까는 서로 긴 나뭇가지를 물고\n이쪽저쪽 당기고 있더구나." } },
		{ 52, Season::Autumn,
			{ L"가만있어 봐라. 귀뚜라미가 운다.",
			  L"내가 한 발짝만 움직여도 조용해져.\n어디 숨어 있는지 통 모르겠구나." },
			{ L"아까 그 귀뚜라미를 드디어 찾았다.",
			  L"문지방 밑에 떡하니 앉아 있더구나.\n오늘 밤은 저 녀석 노래를 들으며 자야지." } },
		{ 52, Season::Winter,
			{ L"가지 위 참새들 좀 봐라.\n털을 부풀리니 꼭 조그만 털실 뭉치 같지?",
			  L"아까는 딱 한 마리였는데\n어느새 옹기종기 다섯 마리구먼." },
			{ L"창틀에 좁쌀을 조금 뿌려 뒀다.",
			  L"내일 아침엔 몇 마리나 찾아오려나.\n한 마리 올 때마다 바둑돌을 놔 봐야지." } },
		{ 54, Season::Winter,
			{ L"봉투 안에 붕어빵 두 마리가 있어.\n동생이랑 한 마리씩 먹으려고.",
			  L"나도 꼬리가 좋고 동생도 꼬리가 좋은데…\n참, 두 마리니까 괜찮구나!" },
			{ L"동생이랑 붕어빵을 나눠 먹었어.",
			  L"꼬리부터 먹었더니 접시에 머리 둘만\n마주 보고 있어서 한참 웃었다." } },
		{ 56, Season::Winter,
			{ L"계단 옆 화분에 눈이 소복이 쌓였어.",
			  L"손바닥만 한 눈사람을 올려 놨더니\n지나가는 애들이 다 인사를 하네." },
			{ L"화분 위 눈사람 말이야.\n누가 목도리도 둘러 줬더라.",
			  L"빨간 털실 한 가닥이야.\n그 조그만 녀석한텐 딱 맞더구나." } },
	};

	constexpr Pages SelectPages(uint32 id, uint32 mapId, Season season, bool storm)
	{
		const auto house = ResidentHomes::House(id);
		const bool home = house && house == mapId;
		if (home && storm)
			return Lines[id].storm;
		if (season != Season::Summer)
			for (const auto& visit : Visits)
				if (visit.id == id && visit.season == season)
					return home ? visit.home : visit.street;
		return home ? Lines[id].home : Lines[id].pages;
	}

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

	void DrawPanel(HDC dc, TownResident& resident, const wchar_t* script, bool lastPage)
	{
		auto* box = GET(ResMgr)->GetSprite(L"MsgBox");
		const auto& line = Lines[resident.GetId()];
		constexpr int x = (GWinSizeX - 640) / 2;
		// The indoor camera and the hill lookout can place the hero below centre. Keep both speakers in view.
		auto* hero = GET(SceneMgr)->GetMyPlayer();
		const bool nearBottom = hero && (VillageMap::IsInterior(hero->info.map_id()) || hero->info.map_id() == VillageMap::HillVillageId) &&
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
		Label(dc, { x+36,y+1,x+197,y+25 }, line.SpeakerName(), 16, Ink, centered);
		const auto character = PlayerArt::Selected();
		const auto* name = PlayerArt::Name(character);
		const auto* garment = character == Protocol::CHARACTER_HARI ? L"치마" : L"셔츠";
		const auto text = std::vformat(script, std::make_wformat_args(name, garment));
		Label(dc, { x+128,y+53,x+615,y+127 }, text.c_str(), 19, Ink, DT_LEFT);
		Label(dc, { x+128,y+133,x+278,y+161 }, L"Esc  대화 종료", 14, RGB(130,85,59), DT_SINGLELINE | DT_VCENTER);
		Label(dc, { x+350,y+133,x+554,y+161 }, lastPage ? L"Space  마치기" : L"Space  다음",
			16, Ink, DT_SINGLELINE | DT_RIGHT | DT_VCENTER);
	}
}

void ResidentDialogue::Start(TownResident& speaker, uint32 mapId, bool storm)
{
	if (!speaker.CanTalk() || !HasLines(speaker.GetId()))
		return;
	_speaker = &speaker;
	// Keep both pages together even if the storm ends during the conversation.
	_pages = SelectPages(speaker.GetId(), mapId, DayClock::CurrentSeason(), storm);
	_page = 0;
	_notice = nullptr;
	// Only the fixed arcade seats are local. Sitting on the bench still pauses the schedule.
	_pending = !speaker.IsFixed();
	if (_pending)
	{
		_deadline = ::GetTickCount64() + 3000;
		SendRequest(speaker.GetId(), false);
	}
}

void ResidentDialogue::OnReply(const Protocol::S_ResidentTalk& reply)
{
	if (!_speaker || _speaker->GetId() != reply.resident_id() || _speaker->IsFixed())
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
	if (_speaker && !_speaker->IsFixed())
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
	else if (input->GetButtonDown(KeyType::SpaceBar) && ++_page == _pages.size())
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
		DrawPanel(dc, *_speaker, _pages[_page], _page + 1 == _pages.size());
	else
	{
		constexpr int cx = GWinSizeX/2, cy = QuickSlots::HintY;
		const int half = notice ? 172 : 124;
		Utils::DrawRectAlpha(dc, { float(cx),float(cy) }, half*2, 34, RGB(34,30,40), 224);
		constexpr auto centered = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
		if (notice || _speaker)
			Label(dc, { cx-half,cy-17,cx+half,cy+17 }, notice ? _notice : L"말을 거는 중…", 16, Cream, centered);
		else if (nearby && nearby->IsSleeping())
		{
			const auto text = std::format(L"{} · 자는 중", Lines[nearby->GetId()].SpeakerName());
			Label(dc, { cx-half,cy-17,cx+half,cy+17 }, text.c_str(), 16, Cream, centered);
		}
		else
		{
			Utils::DrawRectColored(dc, { float(cx-83), float(cy) }, 60, 24, Cream);
			Label(dc, { cx-113,cy-12,cx-53,cy+12 }, L"Space", 15, Ink, centered);
			const wstring_view name = shop ? L"상점 주인" : Lines[nearby->GetId()].SpeakerName();
			const bool finalConsonant = (name.back() - L'가') % 28 != 0;
			const auto prompt = std::format(L"{}{} 대화", name, finalConsonant ? L"과" : L"와");
			Label(dc, { cx-47,cy-16,cx+119,cy+16 }, prompt.c_str(), 16, Cream, centered);
		}
	}

	// The bubble identifies the selected person even in a crowd.
	auto* marked = _speaker ? _speaker : nearby;
	if (marked && !marked->IsSleeping() && !notice)
	{
		const auto pos = marked->GetPos(), camera = GET(SceneMgr)->GetCameraPos();
		// Below the player, an overhead bubble would cover the player's face.
		const auto hero = GET(SceneMgr)->GetMyPlayer()->GetPos();
		const bool umbrella = marked->HasUmbrella();
		const int gapX = abs(int(pos.x) - int(hero.x));
		// Include the 11px half-bubble and 13px tail when testing the player's 64x64 pose.
		const bool beside = umbrella
			? gapX < 32 + 11 && int(pos.y) - marked->BubbleHeight() + 13 > int(hero.y) - 48
			: !marked->IsSeated() && pos.y > hero.y && abs(pos.x - hero.x) < 31.f;
		const int side = pos.x < hero.x ? -1 : 1;
		const int clearance = umbrella ? (std::max)(24, 32 - gapX) + 12 : 28;
		// Leave the price board above the arcade operator readable.
		const bool booth = VillageMap::IsArcadeOwner(marked->GetId());
		const int x = int(pos.x) - int(camera.x) + GWinSizeX/2 + (booth ? -30 : beside ? side*clearance : 0);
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
