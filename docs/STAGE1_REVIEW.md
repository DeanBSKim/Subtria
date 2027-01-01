# 1단계 구현 리뷰

대상은 [stage-1/minimal-vst3의 5e41704](https://github.com/DeanBSKim/Subtria/tree/5e417042af7aba24454556f50ea96cb6d180c955)이다. 아래 위치는 이 커밋 기준이다. 코드 수정은 주 구현 담당에게 맡긴다.

## 1. 높음 · 같은 합산 게인 사이에서도 전환 도중 출력이 급증한다

[ProcessorCore.cpp 55–67, 86–104행](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/src/dsp/ProcessorCore.cpp#L55)에서 Trim과 Output을 선형 배율로 각각 보간한 뒤 곱한다. 두 배율이 반대 방향으로 이동하면 중간의 곱이 양 끝보다 커진다.

**오프라인 재현 성공. 스피커나 헤드폰을 연결해 재생하지 않는다.** 48 kHz 모노, 블록 512, Bypass Off, 고정 진폭 10^(-18/20)을 입력한다. Trim +g와 Output −g로 즉시 초기화하고 한 블록을 처리한다. 다음 블록 시작에서 Trim −g와 Output +g를 동시에 적용한다(스무딩 사용). 480샘플 램프의 240번째 샘플에서 최대값이 나타났다.

| g | 전환 전후 | 전환 중 최대 | 일시 상승 |
|---|---|---|---|
| 6 dB | −18 dBFS | −14.1483 dBFS | 3.8517 dB |
| 12 dB | −18 dBFS | −4.9783 dBFS | 13.0217 dB |
| 24 dB | −18 dBFS | +18.0278 dBFS | 36.0278 dB |

부동소수점 코어에서 측정한 결과다. 실제 장치의 클리핑 여부는 후단 경로에 달려 있다. 이 조건은 두 게인의 동시 자동화로 발생할 수 있다. 현재 코드에는 사용자 프리셋이 없다.

**권장 수정** — 동일한 시간축에서 dB로 보간하거나 동등한 곱셈형 램프를 사용한다. 첫 선형 경로에서는 두 게인의 합이 0 dB일 때 전환 내내 단위 게인을 유지해야 한다. 이후 비선형 처리 도입 시에는 별도의 전환 피크 시험을 둔다.

## 2. 높음 · 손상된 상태가 볼륨을 올릴 수 있다

[StateSerializer.cpp 107–128행](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/src/plugin/StateSerializer.cpp#L107)은 저장하는 schemaVersion을 읽을 때 검사하지 않는다. [PluginProcessorTests.cpp 323–342행](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/tests/PluginProcessorTests.cpp#L323)은 버전 99, Trim NaN, Output 999, Bypass 누락 시 출력 +24 dB와 Bypass 해제를 기대한다. 현재의 테스트 통과 조건 자체가 공연 중 위험하다.

**권장 수정** — 지원 버전과 필수값을 먼저 검증한다. 지원하는 구버전에서 새 필드만 이관하고, 손상되거나 모르는 형식은 기존 상태 전체를 보존한다. 기존 시험의 기대값을 바꾸고 정상 v1 복원도 별도로 확인한다.

## 3. 중간 · 복원 시점과 실시간 전환을 구분해야 한다

[PluginProcessor.cpp 142–148, 176–179행](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/src/plugin/PluginProcessor.cpp#L142)에서 파라미터를 먼저 읽은 뒤 pendingSnap을 소비한다. 그 사이에 복원이 끝나면 이전 값에 즉시 적용 플래그를 쓸 수 있다. 재생 중 복원이 다음 블록에서 즉시 반영되는 경우에는 불연속도 생길 수 있다.

**권장 수정** — 초기 복원은 첫 샘플부터 정확히 적용한다. 재생 중에는 완전한 상태를 한 번에 넘기고 부드럽게 전환한다. 플래그 읽기 순서만 바꿔서는 여러 파라미터의 일관성을 보장할 수 없다. 내부 프리셋 선택에 전체 프로젝트 복원 경로를 그대로 사용하지 않는다.

## 4. 중간 · 장치 재설정과 UI 타이머가 같은 필드를 읽고 쓴다

[PluginEditor.cpp 240–253행](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/src/plugin/PluginEditor.cpp#L240)은 30 Hz로 [코어의 일반 필드](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/src/dsp/ProcessorCore.h#L32)를 읽는다. 다른 스레드에서 prepareToPlay가 실행되어 샘플레이트와 채널 수를 갱신하면 동시 접근 위험이 있다. UI에 전달할 값은 동기화된 별도 상태로 게시하고 창이 열린 상태에서 장치 변경을 반복한다.

## 검증 범위

- Debian 13 x86_64, GCC 14.2.0에서 해당 커밋을 임시 경로에 추출했다. 아래 명령으로 기존 DSP 시험 **12/12 통과**를 확인했다. 1번은 별도 임시 측정으로 재현했다. 2~4번은 정적 리뷰 결과다.
- 이번 검토 환경에는 CMake와 일부 Linux 개발 헤더가 없어 JUCE 플러그인 시험을 재실행하지 않았다. [구현 담당의 Linux 기록](https://github.com/DeanBSKim/Subtria/blob/5e417042af7aba24454556f50ea96cb6d180c955/docs/verification/stage1-linux.md)과 이번 결과를 구분한다. Windows REAPER, ASIO 실연주, 스레드 경합 실측은 미실행이다.

```sh
g++ -std=c++20 -O2 -Isrc tests/DspCoreTests.cpp src/dsp/ProcessorCore.cpp -o test
./test
```
