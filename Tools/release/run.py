"""부리의 전설 Mac 빌드 및 홈서버 배포 도구."""
import argparse
import fcntl
import os
import plistlib
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CLIENT = ROOT / "UnityClient"
OUT = CLIENT / "Builds"
BUNDLE = "com.chunkind.TheLegendOfBeak"
ANDROID = "com.DefaultCompany.UnityClient"
HOST = "ddubu.ddns.net"
PLANS = {
    "ios": ("ios", "upload"),
    "apk": ("apk",),
    "server": ("server",),
    "deploy": ("apk", "ios", "server", "upload"),
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def run(*args, log=None, env=None, stdin=None):
    options = dict(cwd=ROOT, env={**os.environ, **(env or {})}, stdin=stdin)
    if not log:
        return subprocess.check_output(args, text=True, **options).strip()
    print(f"로그 {log}", flush=True)
    with log.open("wb") as output:
        result = subprocess.run(args, stdout=output, stderr=subprocess.STDOUT, **options)
    require(result.returncode == 0, f"{args[0]} 실패. 로그 확인 {log}")


def unity_home():
    version = (CLIENT / "ProjectSettings/ProjectVersion.txt").read_text().splitlines()[0].split()[-1]
    return Path(os.environ.get("BEAK_UNITY_HOME", f"/Applications/Unity/Hub/Editor/{version}"))


def archives():
    for mask in ("ios-*/*.xcarchive/Info.plist", "*.xcarchive/Info.plist"):
        for meta in OUT.glob(mask):
            with meta.open("rb") as f:
                props = plistlib.load(f).get("ApplicationProperties", {})
            if props.get("CFBundleIdentifier") == BUNDLE:
                yield props


def next_number(mode):
    # 업로드 도중 연결이 끊기더라도 같은 번호를 재사용하지 않는다.
    if mode == "ios":
        numbers = [1]
        numbers.extend(int(p["CFBundleVersion"]) for p in archives())
    else:
        settings = (CLIENT / "ProjectSettings/ProjectSettings.asset").read_text()
        numbers = [int(re.search(r"AndroidBundleVersionCode: (\d+)", settings)[1])]
        for path in OUT.glob("TheLegendOfBeak-Android-v*.apk"):
            if path.stem.split("-v")[-1].isdigit():
                numbers.append(int(path.stem.split("-v")[-1]))
    for folder in OUT.glob(f"{mode}-*"):
        if folder.is_dir() and folder.name.split("-")[-1].isdigit():
            numbers.append(int(folder.name.split("-")[-1]))
    return max(max(numbers) + 1, int(os.getenv(f"BEAK_{mode.upper()}_MIN_BUILD", "1")))


def team_id():
    team = os.getenv("BEAK_APPLE_TEAM")
    if not team:
        teams = {p["Team"] for p in archives() if p.get("Team")}
        if len(teams) == 1:
            team = teams.pop()
    require(re.fullmatch("[A-Z0-9]{10}", team or ""), "BEAK_APPLE_TEAM에 Apple 개발자 팀 ID를 설정하세요.")
    return team


def xcode_env():
    return {"DEVELOPER_DIR": os.getenv("DEVELOPER_DIR", "/Applications/Xcode.app/Contents/Developer")}


def build_player(mode, number, folder):
    home = unity_home()
    target = "iOS" if mode == "ios" else "Android"
    output = folder / ("Xcode" if mode == "ios" else "player.apk")
    log = folder / "unity.log"
    # 에디터 잠금과 플랫폼별 PlayerSettings 변경이 원본에 영향을 주지 않게 분리한다.
    print(f"{target} {number} 저장된 파일을 임시 프로젝트에서 빌드합니다.", flush=True)
    with tempfile.TemporaryDirectory(prefix="beak-build-") as tmp:
        project = Path(tmp) / "UnityClient"
        for name in ("Assets", "Packages", "ProjectSettings"):
            shutil.copytree(CLIENT / name, project / name)
        editor = project / "Assets/Editor"
        editor.mkdir(exist_ok=True)
        shutil.copyfile(HERE / "BeakBuild.cs", editor / "BeakBuild.cs")
        if mode == "ios":
            icon = OUT / "iOS-TestFlight/Unity-iPhone/Images.xcassets/AppIcon.appiconset/Icon-Store-1024.png"
            if not icon.exists():
                icon = home / "Unity.app/Contents/Resources/UnityPlayerIcon.png"
            shutil.copyfile(icon, project / "Assets/BeakBuildIcon.png")
        # CoreAudio 응답 대기 시 임시 에디터에서만 오디오 출력 초기화를 생략한다.
        headless = ["-disableAudio"] if os.environ.get("BEAK_SKIP_EDITOR_AUDIO") == "1" else []
        run(home / "Unity.app/Contents/MacOS/Unity", "-batchmode", *headless, "-quit",
            "-projectPath", project, "-buildTarget", target, "-executeMethod", "BeakBuild.Run",
            "-logFile", log, env={**xcode_env(), "BEAK_NUMBER": str(number), "BEAK_OUTPUT": str(output)},
            log=folder / "unity-launch.log")
    require(output.exists() and f"BEAK_OK {target} {number}" in log.read_text(errors="replace"),
            f"Unity 결과 확인 실패 {log}")
    return output


def verify_apk(path, number):
    base = unity_home() / "PlaybackEngines/AndroidPlayer"
    versions = [p for p in (base / "SDK/build-tools").iterdir() if re.fullmatch(r"[0-9.]+", p.name)]
    tools = max(versions, key=lambda p: tuple(map(int, p.name.split("."))))
    run(tools / "apksigner", "verify", path, env={"JAVA_HOME": str(base / "OpenJDK")})
    info = run(tools / "aapt", "dump", "badging", path)
    require(f"name='{ANDROID}' versionCode='{number}'" in info and "arm64-v8a" in info
            and "launchable-activity:" in info, "APK 패키지, 버전 또는 실행 정보 불일치")


def build_apk(number, folder):
    path = build_player("apk", number, folder)
    verify_apk(path, number)
    result = OUT / f"TheLegendOfBeak-Android-v{number}.apk"
    require(not result.exists(), f"이미 존재하는 APK {result}")
    path.rename(result)
    print(f"APK 검증 완료 {result}", flush=True)


def verify_archive(archive, number):
    with (archive / "Info.plist").open("rb") as f:
        props = plistlib.load(f)["ApplicationProperties"]
    require(props["CFBundleIdentifier"] == BUNDLE and props["CFBundleVersion"] == str(number)
            and props["Team"] == team_id(), "Apple 팀, 번들 ID 또는 빌드 번호 불일치")
    app, = (archive / "Products/Applications").glob("*.app")
    run("codesign", "--verify", "--deep", "--strict", app)


def build_ios(number, folder):
    project = build_player("ios", number, folder)
    icons = project / "Unity-iPhone/Images.xcassets/AppIcon.appiconset"
    require(any(icons.glob("*1024*.png")), "App Store 아이콘 내보내기 실패")
    archive = folder / "Beak.xcarchive"
    run("xcodebuild", "-project", project / "Unity-iPhone.xcodeproj", "-scheme", "Unity-iPhone",
        "-configuration", "Release", "-destination", "generic/platform=iOS", "-archivePath", archive,
        "-derivedDataPath", OUT / "iOS-DerivedData", "-allowProvisioningUpdates",
        f"DEVELOPMENT_TEAM={team_id()}", "CODE_SIGN_STYLE=Automatic", "archive",
        log=folder / "archive.log", env=xcode_env())
    verify_archive(archive, number)
    print(f"아카이브 검증 완료 {archive}", flush=True)
    return archive


def upload(archive):
    folder = archive.parent
    options = folder / "Internal.plist"
    with options.open("wb") as f:
        plistlib.dump(dict(method="app-store-connect", destination="upload", signingStyle="automatic",
                           testFlightInternalTestingOnly=True, manageAppVersionAndBuildNumber=False,
                           uploadSymbols=True), f)
    log = folder / "upload.log"
    if log.exists():
        require("Upload succeeded" not in log.read_text(errors="replace"), "이미 업로드된 빌드입니다.")
        log.rename(folder / f"upload-{log.stat().st_mtime_ns}.log")
    run("xcodebuild", "-exportArchive", "-archivePath", archive, "-exportPath", folder / "Upload",
        "-exportOptionsPlist", options, "-allowProvisioningUpdates", log=log, env=xcode_env())
    require("Upload succeeded" in log.read_text(errors="replace"), f"Apple 접수 결과 확인 필요 {log}")
    print("TestFlight 내부 업로드 접수 완료. 처리 상태와 그룹 배포는 App Store Connect에서 확인하세요.")


def pack_server(destination):
    # Docker 빌드 입력과 운영 스크립트만 포함한다. .env와 저장 파일은 전송하지 않는다.
    patterns = ("ServerCore/*.h", "ServerCore/*.cpp", "Common/*.h", "Common/VillageMap.cpp",
                "Server/Common/*.h", "Server/Common/*.cpp", "Server/Common/*.cc", "Server/Common/*.inl",
                "Server/Linux/*.cpp", "Server/Linux/*.h", "Server/Linux/CMakeLists.txt",
                "Server/Linux/Dockerfile*", "Server/Linux/compose*.yaml", "Server/Linux/tailscale/serve.json",
                "Server/Linux/smoke.py", "Server/Linux/README.md", "Resources/Data/**/*.txt",
                "Resources/Tilemap/**/*.txt")
    with tarfile.open(destination, "w:gz") as tar:
        for pattern in patterns:
            for path in sorted(ROOT.glob(pattern)):
                require(path.resolve() == path and path.is_file(), f"전송할 수 없는 파일 {path}")
                tar.add(path, arcname=path.relative_to(ROOT), recursive=False)


def ssh():
    cmd = ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=8",
           "-o", "ServerAliveInterval=15", "-p", "8888"]
    socket = Path.home() / ".ssh/ck-home-session"
    if socket.is_socket():
        cmd.extend(["-S", str(socket)])
    return [*cmd, f"ck@{HOST}"]


def deploy_server():
    with tempfile.TemporaryDirectory(prefix="server-", dir=OUT) as tmp:
        path = Path(tmp)
        pack_server(path / "source.tar.gz")
        log = OUT / f"{path.name}.log"
        script = (HERE / "server.sh").read_text()
        with (path / "source.tar.gz").open("rb") as data:
            run(*ssh(), "bash -c " + shlex.quote(script), stdin=data, log=log)
        print(log.read_text(errors="replace").splitlines()[-1], flush=True)
        print("실제 게임 주소 접속 확인", flush=True)
        print(run(sys.executable, ROOT / "Server/Linux/smoke.py", HOST))


def execute(mode, dry_run=False):
    plan = PLANS[mode]
    print(" → ".join(plan), flush=True)
    if dry_run:
        for name in plan:
            if name in ("apk", "ios"):
                print(name, next_number(name), unity_home())
            elif name == "server":
                print(f"게임 서버 {HOST}:8989")
            elif name == "upload":
                print(f"TestFlight 내부 테스트 {BUNDLE}")
        return
    if "ios" in plan:
        team_id()
        run("xcodebuild", "-checkFirstLaunchStatus", env=xcode_env())
    if "server" in plan:
        run(*ssh(), 'test "$(hostname -s)" = ck-home && docker inspect beak-server-1 --format "{{.State.Running}}" | grep -x true')
    for name in plan:
        print(f"시작 {name}", flush=True)
        if name in ("apk", "ios"):
            n = next_number(name)
            folder = OUT / f"{name}-{n}"
            folder.mkdir()
            if name == "apk":
                build_apk(n, folder)
            else:
                archive = build_ios(n, folder)
        elif name == "server":
            deploy_server()
        else:
            upload(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=PLANS)
    parser.add_argument("--dry-run", action="store_true", help="실행 순서와 예상 번호만 표시")
    parser.add_argument("--resume", type=int, help="Apple 미접수가 확인된 기존 ios-N 빌드 업로드만 재시도")
    args = parser.parse_args()
    if args.resume is not None and (args.mode != "ios" or args.resume < 1 or args.dry_run):
        parser.error("--resume은 ios에 양수 빌드 번호로만 사용할 수 있습니다.")
    if args.dry_run:
        return execute(args.mode, True)
    OUT.mkdir(exist_ok=True)
    with (OUT / ".release.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            sys.exit("이미 빌드 또는 배포가 진행 중입니다.")
        if args.resume:
            archive = OUT / f"ios-{args.resume}" / "Beak.xcarchive"
            verify_archive(archive, args.resume)
            upload(archive)
        else:
            execute(args.mode)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(f"중단 — {error.cmd[0]} 종료 코드 {error.returncode}")
    except (OSError, RuntimeError, ValueError, KeyError) as error:
        sys.exit(f"중단 — {error}")
