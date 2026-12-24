#!/usr/bin/env bash
# SSH 표준 입력으로 전달된 빌드 소스만 새 디렉터리에서 풀고 검증한다.
set -euo pipefail
cd "$HOME/TheLegendOfBeak"
[[ $(hostname -s) == ck-home && -d source && ! -L source ]]
exec 9>.beak-deploy.lock
flock -n 9 || { echo "다른 배포 진행 중" >&2; exit 1; }
service=beak-server-1
old=$(docker inspect -f '{{.Image}}' "$service")
volume() { docker inspect -f '{{range .Mounts}}{{if eq .Destination "/saves"}}{{.Name}}{{end}}{{end}}' "$service"; }
[[ $(volume) == beak_saves ]]
bind=$(docker inspect -f '{{(index (index .NetworkSettings.Ports "8989/tcp") 0).HostIp}}' "$service")
[[ "$bind" == 192.168.45.42 ]]
compose() { docker compose -f source/Server/Linux/compose.yaml up -d --no-deps --no-build server; }
idle() {
    local sockets
    sockets=$(docker exec "$service" cat /proc/net/tcp /proc/net/tcp6) || return 1
    awk '$2 ~ /:231D$/ && $4=="0A"{listening=1}
         $2 ~ /:231D$/ && $4=="01"{n++}
         END{print "현재 연결", n+0; exit(!listening || n>0)}' <<<"$sockets"
}
stage=$(mktemp -d source-next-XXXXXXXX)
id=${stage#source-next-}
backup=source-before-$id
tag=beak-server:release-$id
probe=
swapping=0
cleanup() {
    local status=$?
    trap - EXIT
    if [[ -n "$probe" ]]; then docker stop -t 2 "$probe" >/dev/null || true; fi
    if (( swapping )) && [[ -d "$backup" ]]; then
        echo "검증 실패, 기존 버전 복구 중" >&2
        if [[ -d source ]]; then mv source "$stage"; fi
        mv "$backup" source
        docker tag "$old" beak-server:latest
        compose
        [[ $(docker inspect -f '{{.Image}} {{.State.Running}}' "$service") == "$old true" ]]
        echo "기존 이미지 복구 확인" >&2
    fi
    if [[ "$stage" == source-next-???????? && -d "$stage" ]]; then rm -rf -- "$stage"; fi
    exit "$status"
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
tar -xzf - --no-same-owner -C "$stage"
# 운영 설정과 서버에서 따로 내보낸 맵은 유지한다.
cp -p source/Server/Linux/.env "$stage/Server/Linux/.env"
if [[ -d source/Resources/Data/UnityMaps ]]; then
    mkdir -p "$stage/Resources/Data/UnityMaps"
    cp -an source/Resources/Data/UnityMaps/. "$stage/Resources/Data/UnityMaps/"
fi
cmp source/Server/Linux/compose.yaml "$stage/Server/Linux/compose.yaml" || {
    echo "운영 Compose 설정 변경은 별도로 확인하세요." >&2; exit 1;
}
docker build -f "$stage/Server/Linux/Dockerfile" -t "$tag" "$stage"
probe=$(docker run -d --rm --read-only --tmpfs /saves:uid=10001,gid=10001 -p 127.0.0.1::8989 "$tag")
port=$(docker port "$probe" 8989/tcp |cut -d: -f2)
[[ "$port" =~ ^[0-9]+$ ]]
sleep 1
python3 "$stage/Server/Linux/smoke.py" 127.0.0.1 "$port" --melee
docker stop -t 2 "$probe" >/dev/null
probe=
[[ ! -e "$backup" && $(docker inspect -f '{{.Image}}' "$service") == "$old" ]]
docker tag "$old" "beak-server:before-$id"
idle || { echo "접속 중이거나 연결 상태를 확인할 수 없어 교체 중단" >&2; exit 1; }
swapping=1
mv source "$backup"
mv "$stage" source
docker tag "$tag" beak-server:latest
compose
sleep 1
[[ $(docker inspect -f '{{.Image}}' "$service") == "$(docker image inspect -f '{{.Id}}' "$tag")" ]]
[[ $(volume) == beak_saves ]]
python3 source/Server/Linux/smoke.py "$bind"
swapping=0
echo "서버 배포 완료 $tag / 백업 $backup"
