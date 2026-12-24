# 부리의 전설 배포

이 저장소의 Codex 채팅에서 명령을 단독으로 보내거나 개발 요청 끝에 붙인다. 예를 들어 “이동 판정 수정하고 /apk”라고 요청할 수 있다. 명령을 설명하는 대화에서는 실행하지 않는다.

| 채팅 명령 | 실행 범위 |
| --- | --- |
| `/ios` | Unity iOS 내보내기, Xcode 아카이브 및 서명 검증, TestFlight 내부 전용 업로드 |
| `/apk` | Android APK 빌드 후 서명, 패키지, 버전, ARM64 및 실행 정보 확인 |
| `/server` | 홈서버 Docker 이미지 빌드, 임시 서버 테스트, 게임 서버 교체 및 실제 주소 확인 |
| `/deploy` | APK와 iOS 아카이브를 차례로 검증하고 서버 배포가 성공하면 TestFlight에 업로드 |

명령 해석은 프로젝트의 AGENTS.md와 .agents/skills에서 처리한다. 앱에서 슬래시 입력을 가로채면 “/ios 실행해줘”처럼 일반 메시지로 보내거나 `$ios`처럼 스킬 이름으로 호출한다. Git 커밋과 푸시, APK 외부 전송, 홈서버 이외의 서비스 변경은 하지 않는다.

## Mac에서 실행

저장소 루트에서 Python 3.10 이상으로 실행한다. 외부 파이썬 패키지는 필요 없다.

```sh
python3 Tools/release/run.py deploy --dry-run
python3 Tools/release/test_release.py
```

`--dry-run`은 예상 번호와 순서만 표시한다. 실제 실행은 `python3 Tools/release/run.py apk`처럼 대상 하나를 지정한다. `ios`, `server`, `deploy`는 외부에 변경을 적용한다. 같은 작업 폴더에서 동시에 실행하면 두 번째 실행은 중단된다.

### 모바일

- Unity Hub 기본 설치 경로에서 ProjectVersion.txt에 지정된 버전을 찾는다. 설치 경로가 다르면 Unity.app을 포함한 폴더를 `BEAK_UNITY_HOME`으로 지정한다. Android와 iOS 모듈은 해당 플랫폼을 빌드할 때만 필요하다.
- 디스크에 저장된 Assets, Packages, ProjectSettings를 사용한다. 커밋 전 변경도 포함하며 에디터의 미저장 변경은 제외한다. 에디터 잠금과 플랫폼별 설정 변경을 격리하기 위해 매 빌드마다 임시 프로젝트를 만들고 빌드 후 정리한다. 빌드 도중 원본을 변경하면 두 플랫폼의 내용이 달라질 수 있다.
- 결과와 로그는 `UnityClient/Builds/`에 남는다. APK는 `TheLegendOfBeak-Android-v번호.apk`, iOS는 `ios-번호/Beak.xcarchive`이다. 기존 앱의 패키지와 서명을 유지하려면 같은 Mac에서 기존 키체인 및 Android 키스토어를 사용한다.
- 플랫폼별 빌드 번호를 로컬 파일과 실행 폴더에서 계산한다. 실패한 번호도 예약된다. 다른 Mac에서 배포했거나 기록을 지웠다면 `BEAK_IOS_MIN_BUILD`, `BEAK_APK_MIN_BUILD`에 각각 다음 사용 가능한 번호를 지정한다.
- Xcode에서 유료 개발자 계정에 로그인해 둔다. 팀은 같은 번들 ID의 기존 아카이브에서 찾는다. 기록이 없거나 여러 팀이면 `BEAK_APPLE_TEAM`에 10자리 팀 ID를 지정한다. 인증서 및 암호를 저장소에 넣지 않는다.
- 본인용 TestFlight 앱은 `com.chunkind.TheLegendOfBeak`이다. 업로드 성공은 Apple 접수까지 의미한다. [App Store Connect](https://appstoreconnect.apple.com/apps/6851223409/testflight/ios)에서 처리 상태와 내부 그룹 자동 배포 설정을 확인한다. 테스터 추가나 수출 규정 응답은 자동으로 변경하지 않는다.
- 인증 오류가 나면 Xcode의 Apple Accounts와 Mac 키체인을 확인한다. Apple이 빌드를 받지 않았음을 확인한 후에만 `python3 Tools/release/run.py ios --resume 2`처럼 실패한 아카이브 번호를 지정한다. 이미 배포된 서버와 APK는 다시 만들 필요가 없다.

### 홈서버

- `ck@ddubu.ddns.net`의 SSH 포트 8888을 사용한다. 기존 `~/.ssh/ck-home-session` 또는 이미 설정된 SSH 키 인증이 필요하다. 접속에 실패하면 기존 방식으로 인증을 복구한다. 호스트 키 검증은 유지한다.
- 홈서버의 `~/TheLegendOfBeak/source`와 `beak-server-1`을 기준으로 한다. 서버 빌드 원본과 맵은 로컬 저장본을 사용한다. 운영 .env와 beak_saves 볼륨은 유지한다. Unity에서 편집한 맵은 서버용 파일로 먼저 내보낸다. 이미 서버에만 존재하는 UnityMaps 파일은 보존한다.
- 새 이미지를 임시 저장소와 루프백 포트에서 검사한다. 연결 중인 플레이어가 있거나 상태를 읽지 못하면 교체하지 않는다. 교체 순간에는 잠시 접속이 끊길 수 있다.
- 교체 후 홈서버 내부 테스트가 실패하면 이전 이미지와 소스 복구를 시도한다. 성공 후 백업은 `source-before-식별자`, `beak-server:before-식별자`로 보관한다. 외부 주소 확인이나 Apple 업로드 단계에서 실패하더라도 이미 검증된 운영 서버는 유지된다.
- SSH가 끊기면 무작정 재배포하지 않는다. `server-*.log`, 서버의 현재 이미지와 컨테이너 상태, 백업 폴더를 확인한다. 현재 운영 상태가 불명확하면 원인을 보고한다.
