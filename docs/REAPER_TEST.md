# Windows에서 Subtria 실연주 테스트하기

대상은 Windows x64, REAPER, Scarlett Solo 4세대, 헤드폰, 베이스다. 핵심은 같은 연주로 음색을 비교한 뒤 직접 연주하며 손끝의 반응과 지연을 확인하는 것이다. 현재 내부 프리셋은 Init과 Silk 두 가지다.

## 1. 빌드와 스캔

Git, Visual Studio 2022 또는 Build Tools 2022의 **C++를 사용한 데스크톱 개발**(MSVC x64, Windows SDK), CMake 3.22 이상이 필요하다. 첫 구성 때 JUCE 9.0.7을 내려받는다. REAPER를 종료하고 PowerShell에서 진행한다. 아래 첫 두 줄은 새 폴더에 테스트용으로 받을 때만 사용한다.

```powershell
git clone --branch stage-1/minimal-vst3 https://github.com/DeanBSKim/Subtria.git Subtria-test
Set-Location Subtria-test
git log -1 --oneline
cmake --preset windows-msvc
cmake --build --preset windows-release --parallel 4
ctest --preset windows-release --output-on-failure -V
Resolve-Path .\build\windows-msvc\Subtria_artefacts\Release\VST3
```

명령 오류가 생기면 다음 단계로 넘어가기 전에 첫 오류를 확인한다. 기존 작업 폴더를 쓸 경우 해당 브랜치에서 로컬 변경을 먼저 확인하고 최신 커밋을 사용한다.

- 자동 시험의 기대 결과는 CTest 2개 모음 통과, 내부 DSP 23개와 플러그인 17개 통과다.
- REAPER의 **Options → Preferences → Plug-ins → VST**에서 위 마지막 명령이 출력한 VST3 폴더를 검색 경로에 추가하고 다시 스캔한다. 기존 경로는 유지한다. 설치 폴더에 복사할 필요가 없다.
- 트랙의 **FX**에서 `Subtria`를 검색해 VST3를 넣는다. 화면 상단에 Revert가 보이는지 확인한다. 옛 버전이 나오면 중복 설치된 경로와 스캔 캐시를 확인한다. 다시 빌드할 때는 REAPER를 종료한다.

## 2. 입력과 모니터링

1. 헤드폰 음량을 줄이고 베이스를 Scarlett 전면 6.35 mm 입력에 꽂는다. INST를 켜고 Direct Monitor를 끈다. 헤드폰도 Scarlett에 연결한다.
2. **Preferences → Audio → Device**에서 ASIO와 Focusrite USB ASIO를 선택한다. 입력 범위에 두 채널을 포함한다. 48 kHz와 128 samples부터 시작한다. 설정이 반영되지 않으면 Focusrite 드라이버 패널을 확인한다.
3. 빈 프로젝트에 트랙 하나를 만든다. 녹음 대기와 입력 모니터링을 켜고 **Input: Mono → Input 2**를 우선 확인한다. 드라이버 표기가 다르면 베이스를 칠 때 미터가 움직이는 모노 채널을 고른다.
4. 플러그인 Init, TRIM과 MASTER 0 dB, GLOBAL EQ Off에서 시작한다. 세게 연주한 피크가 대략 −12~−6 dBFS가 되도록 인터페이스 게인을 맞춘다. 과입력이면 하드웨어 게인을 먼저 내린다. 플러그인 입력 미터는 TRIM 이후를 표시한다.
5. 헤드폰 음량을 천천히 올린다. 이중으로 들리면 Direct Monitor, 중복 트랙, 다른 모니터링 경로를 점검한다. **BYPASS는 MASTER 감쇠도 우회한다.** 큰 음량 차이가 있는 상태에서 전환하지 않는다.

## 3. 같은 연주로 비교하기

트랙 녹음 모드를 기본 **Record: input (audio or MIDI)**로 두고 일반 트랙 FX에 Subtria를 넣는다. Input FX는 비워 둔다. 약한 핑거, 강한 악센트, E현 개방음과 긴 음, 짧은 뮤트, 마지막 2초 무음을 포함한 20~30초 DI를 녹음한다. 녹음 대기를 해제하고 루프 재생한다. 처음에는 자동화 쓰기를 끄고 플러그인 내부 선택기를 사용한다.

| 조작 | 기대 결과 |
|---|---|
| Init, TRIM·MASTER 0 dB, GLOBAL EQ Off에서 BYPASS 전환 | 안정된 구간의 원음, 음량, 좌우 위치가 유지된다. |
| Silk 선택 후 PRESET LVL로 Init과 체감 음량 맞추기 | 원본 Silk는 DRIVE 32%, BLEND 45%다. 약한 터치의 선명함, 강한 음의 배음, 저음의 두께를 따로 평가한다. |
| Silk에서 BLEND 0%로 내리고 DRIVE를 바꾼 후 무음에서 BLEND 올리기 | 0%에서는 DRIVE의 영향이 사라진다. PUNCH와 EQ는 남는다. 무음에서 저음이 다시 튀지 않아야 한다. |
| BASS를 +3 dB에서 0 dB로 복귀, GLOBAL EQ On에서 HPF를 50 Hz에서 Off로 내리기 | 저역은 자연스럽게 돌아오고 전환 순간에 딱 소리가 없어야 한다. |
| TRIM −3 dB, MASTER −6 dB, GLOBAL EQ On, LOW HZ 120, LOW DB −3으로 설정한 뒤 Init ↔ Silk 전환 | 좌우 영역의 값이 유지된다. 중앙 음색만 바뀐다. 이 시험 동안 BYPASS는 끈다. |
| Silk의 DRIVE를 55%로 편집하고 Revert 클릭 | 별표가 뜨고 Revert가 활성화된다. 누르면 32%로 돌아가고 별표가 사라진다. 공연장 보정은 유지된다. |
| 다시 55%로 편집한 채 프로젝트를 저장하고 REAPER를 완전히 종료한 뒤 재열기 | Silk, 편집값, 별표, TRIM, MASTER, 공연장 보정까지 복원된다. 저장 직후와 재열기 후 같은 구간의 첫 음을 비교한다. |

Init은 중앙 음색만 초기화한다. 편집한 음색은 다른 프리셋 선택 전에 프로젝트로 저장한다. 사용자 음색만 별도 파일로 저장하는 브라우저는 아직 없다. REAPER 자체 프리셋은 입력과 보정까지 포함할 수 있다.

외부 호스트에서 Program과 DRIVE를 동일 처리 블록에 함께 보내면 적용 순서에 따라 공장값이 남을 수 있다. 먼저 프리셋을 전환하고 재생한 뒤 DRIVE를 바꾼다. 같은 시점에 두 자동화 이벤트가 꼭 필요하면 별도 시험으로 결과를 기록한다.

## 4. 직접 연주하기

루프를 멈추고 녹음 대기와 모니터링을 다시 켠다. 128 samples에서 5분 연주하고 괜찮으면 64, 끊기면 256을 시험한다. 연주하면서 창 개폐와 프리셋 전환을 반복한다. 다른 트랙에 새 인스턴스를 추가해 설정이 독립적인지도 확인한다. 하단 Latency는 플러그인 자체 지연이다. 인터페이스 왕복 지연은 포함하지 않는다.

문제가 있으면 헤드폰 음량을 내리고 재현 가능한 최소 동작을 남긴다. 음색 피드백은 아래 형식이면 충분하다.

```text
커밋 / REAPER 버전 / 드라이버 버전
샘플레이트 / 버퍼 / 연주 시간 / 끊김 횟수
문제가 난 프리셋과 조작 순서 / 예상과 실제 결과
Silk의 약한 터치 / 강한 터치 / E현 저역 / 가장 거슬린 점
재열기 후 DRIVE, GLOBAL EQ, MASTER 값
```
