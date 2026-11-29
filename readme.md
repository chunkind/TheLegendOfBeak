$src = "C:\git\ck_dot_art\rpg"
$dst = "C:\git\TheLegendOfBeak\Resources\Sprite"
Get-ChildItem $src -Recurse -Filter *.png | ForEach-Object {
    $target = Join-Path $dst $_.FullName.Substring($src.Length + 1)
    New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
    Copy-Item $_.FullName $target -Force
}

python Tools/png2bmp32.py C:\\git\\TheLegendOfBeak\\Resources\\Sprite\\Building
python Tools/png2bmp32.py C:\\git\\TheLegendOfBeak\\Resources\\Sprite\\UI

### 사용법

```
python Tools\png2bmp32.py 파일.png                        # 같은 폴더에 파일_a.bmp 생성
python Tools\png2bmp32.py a.png b.png                     # 여러 개 한 번에
python Tools\png2bmp32.py C:\git\ck_dot_art\rpg\ui        # 폴더 안의 *.png 전부
python Tools\png2bmp32.py a.png -o Resources\Sprite\UI    # 출력 폴더 지정
python Tools\png2bmp32.py a.png -s ""                     # 접미사 제거 (이름.bmp)

python png2bmp32.py C:\\git\\TheLegendOfBeak\\Resources\\Sprite\\Building        # 폴더 안의 *.png 전부

python png2bmp32.py C:\\git\\TheLegendOfBeak\\Resources\\Sprite\\UI
```

* Client
일반 -> 출력 디렉토리
$(SolutionDir)Libraries\Client\$(Configuration)\
일반 -> 중간 디렉토리
$(SolutionDir)Intermediate\Client\$(Configuration)\
C/C++ -> 일반 -> 추가 포함디렉터리
$(SolutionDir)Libraries\Include\;$(SolutionDir)ServerCore\;%(AdditionalIncludeDirectories)
링커 -> 일반 -> 추가 라이브러리 디렉터리
$(SolutionDir)Libraries\Libs\;%(AdditionalLibraryDirectories)

* DummyClient
일반 -> 출력 디렉토리
$(SolutionDir)Binaries\DummyClient\$(Platform)\
일반 -> 중간 디렉토리
$(SolutionDir)Intermediate\DummyClient\$(Platform)\
C/C++ -> 일반 -> 추가 포함디렉터리
$(SolutionDir)Libraries\Include\;$(SolutionDir)ServerCore\;%(AdditionalIncludeDirectories)
링커 -> 일반 -> 추가 라이브러리 디렉터리
$(SolutionDir)Libraries\Libs\;%(AdditionalLibraryDirectories)

* Server
일반 -> 출력 디렉토리
$(SolutionDir)Binaries\$(Platform)\
일반 -> 중간 디렉토리
$(SolutionDir)Intermediate\$(Platform)\
C/C++ -> 일반 -> 추가 포함디렉터리
$(SolutionDir)Libraries\Include\;$(SolutionDir)ServerCore\;%(AdditionalIncludeDirectories)
링커 -> 일반 -> 추가 라이브러리 디렉터리
$(SolutionDir)Libraries\Libs\;%(AdditionalLibraryDirectories)

구성 속성 -> 빌드 이벤트 -> 빌드 전 이벤트 -> 명령줄
call "$(SolutionDir)\Common\protoc\bin\GenPackets.bat"

* ServerCore
일반 -> 출력 디렉토리
$(SolutionDir)Libraries\ServerCore\$(Configuration)\
일반 -> 중간 디렉토리
$(SolutionDir)Intermediate\ServerCore\$(Configuration)\