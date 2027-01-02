# 2A 전환 및 상태 복원 검증

대상은 `8504b75`에서 시작한 이 문서와 같은 커밋의 변경이다. Debian 13 x86_64, GCC 14.2.0, CMake 3.31.6, Ninja, JUCE 9.0.7 (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`)에서 확인했다.

## 재현

```sh
cmake --preset dsp-only
cmake --build --preset dsp-only
ctest --preset dsp-only -V
cmake --preset linux-release -DSUBTRIA_JUCE_DIR=/tmp/sub-juce
cmake --build --preset linux-release
ctest --preset linux-release -V
ctest --preset linux-release --repeat until-fail:10 --output-on-failure
```

로컬 JUCE 경로는 실제 체크아웃으로 변경하거나 해당 옵션을 생략한다. 이번 환경에서는 개발 헤더와 CMake를 임시 디렉터리에 설치했다.

## 측정

DSP 단독 23/23, Linux Release DSP 23/23 및 JUCE 플러그인 17/17 통과. Release의 두 테스트 모음을 각각 10회 추가 반복해 모두 통과했다. 아래 파형 수치는 정규화된 진폭으로 측정했다. 비교 조건은 tests/DspCoreTests.cpp와 tests/PluginProcessorTests.cpp에 있다.

| 조건 | 수정 전 | 수정 후 |
|---|---|---|
| 300 Hz 처리 후 Blend 0으로 1초 무음, 다시 열 때 피크 | 0.0305 | 9.47e-16 이하 |
| 41 Hz 지속음에서 HPF 50 Hz → Off, 최대 인접 샘플 차이 | 약 0.695 | 0.00146 이하 |
| 같은 지속음에서 Bass +12 → 0 dB, 최대 인접 샘플 차이 | 약 0.108 | 0.00506 미만 |
| 빈 블록 뒤 −12 dB 상태 복원, 입력 0.5의 첫 출력 | 0.498563 | 0.125594 ± 1e-6 |
| 중복 Preset Level이 있는 음색 XML | 적용됨 | 거부, 기존 상태 유지 |

필터 및 Blend 시험은 44.1/48/96 kHz에서 수행했다. 빈 블록 시험은 48 kHz다. 기존 동시 게인 변경, 손상된 상태, 복원 중 전환, UI 상태 동시 읽기 시험도 통과했다.

## 외부 호스트

Pedalboard 0.9.26에서 빌드된 Linux VST3 번들을 직접 로드했다. 128 샘플 버퍼, 110 Hz 입력으로 세 샘플레이트의 모노·스테레오 Init 출력 최대 절대 오차가 7e-14 미만이었다. 96 kHz 스테레오에서 Trim −3, Master −6, Global EQ Low −3 dB를 두고 Init → Silk → Init의 원래 출력 복귀를 확인했다. Silk를 선택하고 한 번 처리한 후 Drive를 55%로 편집해 새 인스턴스에 상태를 복원했을 때 동일한 입력에 대한 최대 출력 차이는 0이었다.

**남은 확인 사항** — 이 호스트에서 Program을 직접 변경하면 음색이 바뀌어도 호스트 측 Drive·Blend 읽기가 이전 값으로 남는 경우가 있었다. 또한 Silk 선택과 Drive 55% 변경 사이에 오디오 처리가 없으면 저장 상태에 Silk 기본값 32%가 남았다. 두 요청의 처리 순서를 Windows REAPER에서 재확인해야 한다. 플러그인 내부 선택기와 호스트 Program 자동화를 구분해 기록한다.

Windows 빌드, GUI 실사용, REAPER 프로젝트 재열기, Scarlett ASIO 연주·지연·드롭아웃과 청감은 [실연주 절차](../REAPER_TEST.md)로 별도 확인한다.
