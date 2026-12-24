"""실제 서버나 Apple에 연결하지 않고 배포 분기와 복구를 확인한다."""
import os
import plistlib
import subprocess
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import run


class ReleaseTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        out = patch.object(run, "OUT", self.root)
        out.start()
        self.addCleanup(out.stop)

    def test_plan(self):
        with patch.object(run, "run") as command:
            for mode in run.PLANS:
                run.execute(mode, True)
            command.assert_not_called()
            self.assertFalse(list(self.root.iterdir()))
        self.assertEqual(run.PLANS["deploy"], ("apk", "ios", "server", "upload"))
        self.assertEqual(run.PLANS["ios"], ("ios", "upload"))
        self.assertEqual(run.PLANS["server"], ("server",))
        self.assertEqual(run.PLANS["apk"], ("apk",))

    def test_numbers(self):
        meta = self.root / "ios-4/Beak.xcarchive/Info.plist"
        meta.parent.mkdir(parents=True)
        props = dict(CFBundleIdentifier=run.BUNDLE, CFBundleVersion="4", Team="A123456789")
        meta.write_bytes(plistlib.dumps(dict(ApplicationProperties=props)))
        (self.root / "ios-5").mkdir()
        (self.root / "TheLegendOfBeak-Android-v12.apk").touch()
        with patch.dict(os.environ, {}, clear=True):
            self.assertEqual(run.next_number("ios"), 6)
            self.assertEqual(run.next_number("apk"), 13)
            self.assertEqual(run.team_id(), props["Team"])

    def test_stop_before_upload(self):
        with patch.object(run, "run"), patch.object(run, "team_id"), patch.object(run, "build_apk"), \
             patch.object(run, "build_ios"), patch.object(run, "upload") as upload, \
             patch.object(run, "deploy_server", side_effect=RuntimeError("점검 실패")):
            with self.assertRaises(RuntimeError):
                run.execute("deploy")
            upload.assert_not_called()

    def test_deploy_without_external_services(self):
        client = self.root / "UnityClient"
        for name in ("Assets", "Packages", "ProjectSettings"):
            (client / name).mkdir(parents=True)
        (client / "ProjectSettings/ProjectSettings.asset").write_text("AndroidBundleVersionCode: 2")
        icon = self.root / "Unity.app/Contents/Resources/UnityPlayerIcon.png"
        icon.parent.mkdir(parents=True)
        icon.touch()
        events = []
        copies = []

        def simulate(tool, *args, env=None, log=None, **kw):
            if Path(tool).name == "Unity":
                project = args[args.index("-projectPath") + 1]
                copies.append(project)
                self.assertTrue((project / "Assets/Editor/BeakBuild.cs").is_file())
                target = args[args.index("-buildTarget") + 1]
                events.append(target)
                path = Path(env["BEAK_OUTPUT"])
                if target == "Android":
                    path.touch()
                else:
                    icons = path / "Unity-iPhone/Images.xcassets/AppIcon.appiconset"
                    icons.mkdir(parents=True)
                    (icons / "Icon-Store-1024.png").touch()
                args[args.index("-logFile") + 1].write_text(f"BEAK_OK {target} {env['BEAK_NUMBER']}")
            elif "archive" in args:
                events.append("archive")
            elif "-exportArchive" in args:
                events.append("upload")
                log.write_text("Upload succeeded")

        with patch.object(run, "CLIENT", client), patch.object(run, "unity_home", return_value=self.root), \
             patch.object(run, "run", side_effect=simulate), patch.object(run, "team_id", return_value="A123456789"), \
             patch.object(run, "verify_apk"), patch.object(run, "verify_archive"), \
             patch.object(run, "deploy_server", side_effect=lambda: events.append("server")), \
             patch.dict(os.environ, {}, clear=True):
            run.execute("deploy")
        self.assertEqual(events, ["Android", "iOS", "archive", "server", "upload"])
        self.assertTrue((self.root / "TheLegendOfBeak-Android-v3.apk").exists())
        self.assertFalse(any(p.exists() for p in copies))
        self.assertFalse((client / "Assets/Editor").exists())

    def test_internal_only(self):
        def fake(*args, log, **kw):
            log.write_text("Upload succeeded")
        with patch.object(run, "run", side_effect=fake) as command:
            run.upload(self.root / "Beak.xcarchive")
            options = plistlib.loads((self.root / "Internal.plist").read_bytes())
            self.assertIs(options["testFlightInternalTestingOnly"], True)
            self.assertEqual(options["destination"], "upload")
            with self.assertRaises(RuntimeError):
                run.upload(self.root / "Beak.xcarchive")
            self.assertEqual(command.call_count, 1)

    def test_server_package(self):
        archive = self.root / "server.tar.gz"
        run.pack_server(archive)
        with tarfile.open(archive) as tar:
            names = tar.getnames()
        for f in ("Server/Common/UnityBridge.cpp", "Server/Linux/smoke.py",
                  "Server/Linux/Dockerfile.dockerignore", "Resources/Data/Maps.txt"):
            self.assertIn(f, names)
        self.assertFalse(any(".env" in n or "UnityClient/" in n or "saves/" in n for n in names))

    def test_server_transaction(self):
        # 모든 외부 명령은 임시 디렉터리 안에서 모의 처리한다.
        mocks = r"""
hostname() { echo ck-home; }
flock() { :; }
sleep() { :; }
python3() {
    case "$2" in
        127.0.0.1) [[ "$CASE" != probe ]];;
        192.168.45.42) [[ "$CASE" != rollback ]];;
        *) return 1;;
    esac
}
docker() {
    case "$1" in
        inspect)
            case "$3" in
                *Mounts*) echo beak_saves;;
                *HostIp*) echo 192.168.45.42;;
                *Running*) echo 'old true';;
                *) cat .image;;
            esac;;
        image) echo new;;
        build|stop) :;;
        run) echo probe;;
        port) echo 127.0.0.1:43210;;
        exec)
            case "$CASE" in
                busy) echo '0: 00000000:231D - 0A'; echo '1: 00000000:231D - 01';;
                failure) return 1;;
                empty) :;;
                *) echo '0: 00000000:231D - 0A';;
            esac;;
        tag)
            if [[ "$3" == beak-server:latest ]]; then
                if [[ "$2" == old ]]; then echo old >.image; else echo new >.image; fi
            fi;;
        compose) echo switched >>.switch;;
        *) return 1;;
    esac
}
"""
        script = (run.HERE / "server.sh").read_text()
        package = self.root / "package.tgz"
        run.pack_server(package)
        for case in ("busy", "failure", "empty", "probe", "rollback", "success"):
            with self.subTest(case=case):
                home = self.root / case
                root = home / "TheLegendOfBeak"
                linux = root / "source/Server/Linux"
                linux.mkdir(parents=True)
                (root / ".image").write_text("old")
                (linux / ".env").write_text("test")
                (linux / "compose.yaml").write_bytes((run.ROOT / "Server/Linux/compose.yaml").read_bytes())
                with package.open("rb") as data:
                    result = subprocess.run(["bash", "-c", mocks + script], cwd=home,
                                            env={"HOME": str(home), "CASE": case, "PATH": "/usr/bin:/bin"},
                                            stdin=data, capture_output=True, text=True)
                self.assertEqual(result.returncode == 0, case == "success", result.stderr)
                self.assertEqual((linux / ".env").read_text(), "test")
                self.assertEqual((root / ".image").read_text().strip(), "new" if case == "success" else "old")
                switches = root / ".switch"
                self.assertEqual(len(switches.read_text().splitlines()) if switches.exists() else 0,
                                 {"rollback": 2, "success": 1}.get(case, 0))
                self.assertEqual((linux / "smoke.py").exists(), case == "success")


if __name__ == "__main__":
    unittest.main()
