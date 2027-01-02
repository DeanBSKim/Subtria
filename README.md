# Subtria

[Windows REAPER 실연주 테스트 가이드](docs/REAPER_TEST.md) · [1단계 구현 리뷰](docs/STAGE1_REVIEW.md) · [프리셋과 공연장 보정 계획](docs/SPEC.md#프리셋과-공연장-보정)

연주 강도에 따라 배음이 살아나고 저역의 중심이 유지되는 베이스 프로세서를 만든다.
첫 대상은 Windows REAPER에서 사용하는 단일 VST3 플러그인이다. AU는 이후에 검토한다.

- [Subtria Specification v2.0](docs/SPEC.md)에서 제품 범위와 프리셋·공연장 보정 구조를 확인한다.
- [검증 계획](docs/VERIFICATION.md)에서 재현 절차, 청음 실험과 기록 양식을 확인한다.
- [작업 지침](AGENTS.md)에서 구현과 검토의 역할을 확인한다.
- [1단계 Linux 검증 기록](docs/verification/stage1-linux.md) 및 [리뷰 수정·2A단계 Linux 검증 기록](docs/verification/stage2a-linux.md)에서 오프라인 빌드·테스트 결과를 확인한다.

## 현재 구현 상태 (1단계 리뷰 수정 + 2A단계)

**구현 완료 (Linux 오프라인 검증 통과)**
- **1단계 리뷰 4개 결함 수정** (커밋 `a69c057`):
  1. `Input Trim` / `Preset Level` / `Output` 게인을 dB 도메인 `double` 정밀도로 스무딩하여 반대 방향 전환 중 출력 급증 제거 (`0.000e+00` 오차).
  2. `SubtriaState`의 `schemaVersion`, 필수 파라미터, 유한성·범위를 전체 검증해 손상/미래 버전 시 기존 상태를 100% 보존.
  3. 비블로킹 `TripleBuffer`와 에폭 가드, 첫 유효 오디오 블록 기준으로 초기 복원(샘플 0 즉시 적용)과 실시간 전환(무결 스냅샷 + 스무딩) 분리.
  4. UI 타이머가 `ProcessorCore` 일반 필드 대신 `prepareToPlay()`가 게시하는 원자적 상태(`sampleRate`, `channelCount`, `latency`)만 읽도록 분리.
- **2A단계 공통 프리앰프·EQ 및 상태 분리** (`src/dsp/`, `src/plugin/`):
  - 프리셋 이름 분기가 없는 공통 파라미터 기반 프리앰프(`PreampStage`: 동적 `Punch`, 터치 반응형 포화, 1차 TPT 상보 분할 기반 저역 보호 + `Blend`, 비선형 잔차 전용 5 Hz DC 블로커)와 `Tone EQ`(`Bass`, `Contour`, `Treble`, `Mid Freq`, `Mid Q`), `Preset Level`(`preset_level_db`), `Global EQ`(기본 Off/Flat, 독립 보정).
  - 4범위 상태 분리: **Input**(`input_trim_db`), **Tone/Preset**(`preamp_*`, `eq_*`, `preset_level_db`), **Global/Output**(`global_*`, `output_db`), **Instance**(`bypass`). 기존 v1 파라미터 ID 3개와 `SubtriaState` v1→v2 중립 이관 호환성 유지.
  - 읽기 전용 공장 프리셋 레지스트리(`src/dsp/FactoryPresets.h`): **`Init`** 및 **`Silk`** 등록 (`Grain`, `Wood`는 향후 동일 엔진의 데이터 프리셋으로 추가 예정).
  - 음색 전용 내부 프리셋 XML(`SubtriaTonePreset` v1) 직렬화/역직렬화: 외부 파일에 입력/출력/보정/Bypass가 섞여 있어도 무시하고 음색 값만 엄격 검증.
  - 3영역(`INPUT` | `TONE PRESET` | `GLOBAL / OUTPUT`) 최소 에디터 UI(`760×466`), 공장 프리셋 선택기, `Init` 버튼, 음색 범위 전용 수정 표시(`*`), 30 Hz 원자적 피크 미터.
- **실연주 전환 보완** — Blend 재활성화, HPF Off와 EQ 0 dB 복귀, 빈 오디오 블록 이후 초기 복원, 중복 ID 검증을 추가했다. 공장 음색 편집 시 Revert로 현재 프리셋의 원래 값을 불러온다.
- **오프라인 테스트** — Linux Release에서 `subtria_dsp_tests` 23건, `subtria_plugin_tests` 17건을 검증한다. 이전 단계 기록과 [이번 검증 결과](docs/verification/stage2a-transitions.md)를 구분한다.

**미실행 / 남은 목표**
- Windows MSVC 빌드, Windows REAPER 로드·재생·재열기·자동화·인스턴스 2개·GUI 개폐, Scarlett Solo 4세대(ASIO) 실연주 및 Silk 청음 평가는 미실행 상태다.
- 사용자 프리셋 로컬 파일 저장/브라우저(2B단계), 컴프레서(3단계), Grain·Wood 튜닝·그래프 편집·Inspector(4단계)는 아직 구현하지 않았다.
- 바이너리 재배포 전에 JUCE `9.0.7`의 별도 라이선스(EULA)가 Subtria 배포 조건(`LICENSE.md`)과 맞는지 최종 확인해야 한다.

## 빌드 및 테스트

요구사항: CMake `3.22+`, C++20 컴파일러(C 컴파일러 포함, JUCE 9 요구사항), Ninja(Linux 프리셋) 또는 Visual Studio 17 2022(Windows 프리셋).
플러그인 빌드 시 기본적으로 JUCE 태그 `9.0.7`을 GitHub에서 `FetchContent`로 내려받는다. 로컬 체크아웃을 쓰려면 `-DSUBTRIA_JUCE_DIR=<경로>`를 전달한다.

### Linux — 순수 DSP 코어 (JUCE 없음)

```bash
cmake --preset dsp-only
cmake --build --preset dsp-only
ctest --preset dsp-only --output-on-failure -V
```

### Linux — VST3 + 오프라인 테스트 (Release / Debug)

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure -V

cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug --output-on-failure -V
```

- Release VST3 산출물: `build/linux-release/Subtria_artefacts/Release/VST3/Subtria.vst3`
- Debug VST3 산출물: `build/linux-debug/Subtria_artefacts/Debug/VST3/Subtria.vst3`

### Windows — VST3 + 오프라인 테스트 (MSVC x64)

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure -V
```

- Release VST3 산출물: `build/windows-msvc/Subtria_artefacts/Release/VST3/Subtria.vst3`
- 참고: Windows 프리셋은 아직 Linux 환경에서 실행·검증하지 못했다.

## 이용 조건

- **음악으로 수익을 얻을 수 있다.** 유료 공연, 녹음, 믹싱, 음원 판매와 스트리밍에 사용할 수 있다.
- **소프트웨어 판매는 금지한다.** 코드나 플러그인 자체를 판매하거나 다른 유료 프로그램에 포함해 제공할 수 없다.
- [소프트웨어 이용허락](LICENSE.md)에 따라 소스를 공개하고 수정과 무상 재배포를 허용한다. 판매 제한이 있는 소스 공개형 프로젝트다.
- 문서는 [Apache License 2.0](LICENSE-DOCS)을 따른다. JUCE 결합물은 [배포 조건](docs/SPEC.md#배포)을 별도로 확인한다.
