using System;
using System.Linq;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

public static class BeakBuild
{
    public static void Run()
    {
        var target = EditorUserBuildSettings.activeBuildTarget;
        var number = int.Parse(Environment.GetEnvironmentVariable("BEAK_NUMBER"));
        var output = Environment.GetEnvironmentVariable("BEAK_OUTPUT");
        var scenes = EditorBuildSettings.scenes.Where(s => s.enabled).Select(s => s.path).ToArray();
        if (scenes.FirstOrDefault() != "Assets/Scenes/Opening.unity" ||
            !scenes.Contains("Assets/Scenes/CliffVillage.unity"))
            throw new BuildFailedException("시작 씬과 마을 씬 구성을 확인하세요.");

        if (target == BuildTarget.Android)
        {
            // 기존 설치 위에 업데이트할 수 있도록 패키지 이름을 유지한다.
            PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.Android, "com.DefaultCompany.UnityClient");
            PlayerSettings.Android.bundleVersionCode = number;
            EditorUserBuildSettings.buildAppBundle = false;
            EditorUserBuildSettings.exportAsGoogleAndroidProject = false;
        }
        else if (target == BuildTarget.iOS)
        {
            PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.iOS, "com.chunkind.TheLegendOfBeak");
            PlayerSettings.iOS.buildNumber = number.ToString();
            PlayerSettings.iOS.sdkVersion = iOSSdkVersion.DeviceSDK;
            PlayerSettings.productName = "부리의 전설";
            // 프로젝트에 지정된 앱 아이콘이 없을 때만 스토어용 기본 아이콘을 채운다.
            foreach (var kind in PlayerSettings.GetSupportedIconKinds(NamedBuildTarget.iOS))
            {
                var icons = PlayerSettings.GetPlatformIcons(NamedBuildTarget.iOS, kind);
                var store = icons.FirstOrDefault(i => i.width == 1024);
                if (store == null || store.GetTexture() != null) continue;
                var icon = icons.Select(i => i.GetTexture()).FirstOrDefault(t => t != null)
                    ?? AssetDatabase.LoadAssetAtPath<Texture2D>("Assets/BeakBuildIcon.png");
                if (!icon) throw new BuildFailedException("스토어 아이콘이 필요합니다.");
                store.SetTexture(icon);
                PlayerSettings.SetPlatformIcons(NamedBuildTarget.iOS, kind, icons);
            }
        }
        else throw new BuildFailedException("지원하지 않는 빌드 대상입니다.");

        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions {
            scenes = scenes, target = target, locationPathName = output, options = BuildOptions.None
        });
        if (report.summary.result != BuildResult.Succeeded)
            throw new BuildFailedException($"빌드 실패 {report.summary.totalErrors}");
        Debug.Log($"BEAK_OK {target} {number}");
    }
}
