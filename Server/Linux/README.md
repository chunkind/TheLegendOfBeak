# Ubuntu 게임 서버

Ubuntu 24.04 x86-64에서 검증했다. Windows 서버와 같은 월드, 초대, 저장 형식과 TCP 8989 포트를 사용한다. 리눅스에서는 단일 스레드에서 poll로 최대 100개 연결을 처리한다. Windows 빌드는 기존 Visual Studio 솔루션을 사용한다.

## Docker Compose

저장소 루트에서 실행한다.

```sh
docker compose -f Server/Linux/compose.yaml up -d --build
docker compose -f Server/Linux/compose.yaml logs --tail 30
python3 Server/Linux/smoke.py
```

기본 공개 주소는 호스트의 127.0.0.1이다. 다른 기기에서 접속하려면 Server/Linux/.env에 BEAK_BIND를 서버의 실제 사설 IPv4 또는 VPN IPv4로 지정하고 다시 up 한다. 예를 들어 서버 주소가 192.168.0.10이면 다음과 같이 설정한다.

```ini
BEAK_BIND=192.168.0.10
```

같은 네트워크에서 `python3 Server/Linux/smoke.py 192.168.0.10`으로 두 임시 Unity 세션의 입장, 초대, 이동 동기화, 방장 종료와 방문자 복귀를 확인한다. 기존 캐릭터 파일은 사용하지 않는다. 실제 Unity에서는 **메뉴 → 친구 초대 · 방문 → 서버 주소 · 연결 설정 → 게임 서버**에 두 기기 모두 같은 주소와 포트를 입력한다. 방장이 받은 8자리 코드를 방문자가 입력한다.

서버에 로그인 인증과 통신 암호화가 없다. 인터넷에 직접 포트포워딩하지 말고 집 밖에서는 접근을 제한한 VPN을 사용한다. 컨테이너 내부의 0.0.0.0은 Docker 전용이다. 호스트의 모든 인터페이스에 포트를 게시하지 않는다.

- 서버는 재부팅 후 자동 시작한다. 수동 중지는 `docker compose -f Server/Linux/compose.yaml stop`으로 한다.
- 기존 PC판 캐릭터와 월드 저장 위치는 Docker 볼륨 beak_saves 안의 Server 폴더다. Unity 진행 기록은 각 기기에 저장된다. 볼륨 삭제 옵션은 사용하지 않는다.
- 서버나 맵을 변경하면 다시 빌드한다. 서버 재시작 시 진행 중인 초대와 연결은 종료된다.

## CMake 직접 빌드

Ubuntu 24.04에서 g++, cmake, libprotobuf-dev(3.21.12), make가 필요하다. 저장소에 포함된 protobuf 생성 파일을 사용한다.

```sh
cmake -S Server/Linux -B build/linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux -j 3
./build/linux/beak-server
```

실행 파일의 상위 경로에서 Resources/Data 및 Resources/Tilemap을 찾는다. 다른 경로에서는 BEAK_RESOURCES에 Resources의 절대 경로를 지정한다. 저장 위치는 BEAK_SAVE_DIR로 지정하며 기본값은 실행 작업 폴더의 saves다. 직접 실행할 때도 기본 주소는 127.0.0.1이고 `--bind=192.168.0.10`으로 변경한다.

## 집 밖에서 친구와 접속하기

게임 전용 Tailscale 컨테이너를 선택적으로 추가한다. 서버와 같은 Docker 네트워크에서 TCP 8989만 server:8989로 전달한다. 호스트의 SSH나 사진 서비스를 공유하지 않는다.

```sh
cd Server/Linux
docker compose -f compose.yaml -f compose.vpn.yaml up -d
docker compose -f compose.yaml -f compose.vpn.yaml logs --tail 20 vpn
```

1. 최초 실행 시 본인만 로그에 나온 인증 링크를 열어 beak-game을 연결한다. 인증 상태는 beak_vpn-state 볼륨에 유지한다. 로그와 인증 링크는 공유하지 않는다.
2. [관리 화면](https://login.tailscale.com/admin/machines)에서 beak-game 옆의 **… → Share → Copy invite link → Copy share link**로 일회용 초대 링크를 만든다. 친구에게 이 링크만 전달한다.
3. 친구는 [Tailscale](https://tailscale.com/download)을 설치하고 자기 계정으로 초대를 수락한 뒤 VPN을 켠다. 친구 기기의 Tailscale에서 beak-game에 표시되는 IPv4에 포트 8989를 붙여 Unity 게임 서버로 지정한다. 방장은 집 안에서 기존 사설 주소를 사용해도 된다.
4. 방장이 게임에서 8자리 초대 코드를 발급하고 친구가 **친구 월드 방문**으로 입장한다. Tailscale 기기 공유는 게임 초대와 별개다. 함께 플레이할 필요가 없어지면 관리 화면에서 공유를 취소한다.

```sh
docker compose -f compose.yaml -f compose.vpn.yaml exec vpn tailscale ip -4
docker compose -f compose.yaml -f compose.vpn.yaml exec vpn tailscale serve status
docker compose -f compose.yaml -f compose.vpn.yaml stop vpn
```

마지막 명령은 외부 접속만 중지한다. [Docker 설정](https://tailscale.com/docs/features/containers/docker/docker-params)과 [기기 공유](https://tailscale.com/docs/features/sharing)는 Tailscale 공식 문서를 참고한다.

### 로그인 도중 인증 링크가 바뀌는 경우

처음 로그인할 때 컨테이너가 재시작되면 이전 링크가 만료될 수 있다. Server/Linux에서 아래 명령으로 같은 상태 볼륨을 사용하는 일회용 로그인 컨테이너를 시작한다. 두 컨테이너를 동시에 실행하지 않는다.

```sh
docker compose -f compose.yaml -f compose.vpn.yaml stop vpn
docker compose -f compose.yaml -f compose.vpn.yaml run -d --no-deps --name beak-login --entrypoint tailscaled vpn --tun=userspace-networking --statedir=/var/lib/tailscale
docker exec beak-login tailscale up --hostname=beak-game --accept-dns=false
```

출력된 링크에서 인증을 마치고 다음 명령으로 게임 전용 VPN을 시작한다.

```sh
docker exec beak-login tailscale ip -4
docker stop beak-login && docker rm beak-login
docker compose -f compose.yaml -f compose.vpn.yaml up -d --no-deps vpn
docker exec beak-vpn-1 tailscale serve status
```
