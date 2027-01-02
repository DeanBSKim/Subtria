# Subtria 1단계 리뷰 수정 및 2A단계 Linux 검증 기록

이 문서는 [1단계 구현 리뷰](../STAGE1_REVIEW.md)의 4개 결함 수정과 [제품 명세](../SPEC.md) 2A단계(공통 프리앰프 엔진, 4범위 상태 분리, `Init`·`Silk` 공장 프리셋)의 Linux 오프라인 검증 결과를 기록한다.

## 결과 기록

| 항목 | 기록 내용 |
|---|---|
| 대상 | 브랜치 `stage-1/minimal-vst3` (기준 병합 `f2e4900`, 리뷰 수정 커밋 `a69c057`, 2A단계 구현 커밋 포함). 검증 가설: (1) dB 도메인 스무딩이 반대 방향 게인 전환의 오버슈트를 제거하는가, (2) 상태 전체 검증 및 `TripleBuffer`+에폭이 손상 복원·실시간 전환·UI 경합을 방어하는가, (3) 공통 프리앰프 엔진이 이름 분기 없이 `Init`/`Silk`와 `Blend 0%`/저역 위상 일관성/상태 분리를 만족하는가. |
| 조건 | OS: Ubuntu 24.04 Linux x86_64. 컴파일러: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`. CMake: `3.28.3`, Ninja. JUCE 태그: `9.0.7` (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`). 빌드: `dsp-only`(Release), `linux-release`(Release), `linux-debug`(Debug). 지원 채널: `Mono→Mono`, `Stereo→Stereo`. 호스트·오디오 인터페이스: 없음(오프라인 테스트 전용). |
| 재현 | 1) `cmake --build --preset dsp-only && ctest --preset dsp-only --output-on-failure -V` <br> 2) `cmake --build --preset linux-release && ctest --preset linux-release --output-on-failure -V` <br> 3) `cmake --build --preset linux-debug && ctest --preset linux-debug --output-on-failure -V` <br> 4) `ldd -r build/linux-release/Subtria_artefacts/Release/VST3/Subtria.vst3/Contents/x86_64-linux/Subtria.so` 및 `moduleinfo.json` 확인. |
| 관찰 | **리뷰 수정 단계(`a69c057`)** <br> - `subtria_dsp_tests` **13/13 통과**, `subtria_plugin_tests` **11/11 통과**, 경고 0건. <br> - `test_opposite_gain_transition_unity_invariance` (`g=6, 12, 24 dB`, `44.1/48/96 kHz`, 가변 블록): `opposite_gain_max_abs_err=0.000e+00` (리뷰 당시 `g=24 dB`에서 `+36.0278 dB` 급증). <br> - `test_plugin_realtime_state_switch_no_tearing_or_spike`: `concurrent_switch_max_err=0.000e+00`. <br> **2A단계 최종 빌드(`dsp-only` / `linux-release` / `linux-debug`)** <br> - `subtria_dsp_tests`: **20/20 통과** (`dsp-only` 0.20s, `linux-release` 0.21s, `linux-debug` 0.80s) <br> - `subtria_plugin_tests`: **15/15 통과** (`linux-release` 0.09s, `linux-debug` 0.27s, Debug에서 JUCE `jassert`·누수 경고 없음) <br> - 컴파일 경고/오류: **0건** (기존 `-Wfloat-equal` 3건도 `isExactEqual` / `std::abs` 헬퍼로 제거됨). <br> - 주요 실측값: `Init` 중립 오차 `0`, 프리셋 이름 불변성 차이 `0`, `Silk` 배음비(`-30 dBFS` `0.0063` → `-12 dBFS` `0.0433`), `Punch` 어택 비 `1.9953`, `Blend 0~100%` 저역(`30.87, 41.20, 55, 82.41, 140 Hz`, `-42 dBFS`) 최악 딥 `-0.00059 dB`, Global EQ `120 Hz` `-3.000 dB` / `4 kHz` `-0.001 dB`, Tone Contour `420 Hz` `-3.000 dB`, `Silk+Global EQ` 블록 분할 최대 차이 `0.000e+00`, 3중 반대 게인 전환(`Trim+Preset+Output=0 dB`) 최대 오차 `0.000e+00`. <br> - VST3 산출물: `Subtria.so` (`13,099,920` bytes), `moduleinfo.json` (`Subtria`, `0.1.0`, `VST 3.8.0`, `Fx|Dynamics`), `ldd -r` 미해결 심볼 없음. |
| 판정 | - **통과 (Linux 오프라인):** 리뷰 결함 1~4 회귀 방지, 공통 프리앰프·EQ·`Init`/`Silk`, `Input/Tone/Global/Instance` 상태 분리, v1→v2 중립 이관, 음색 전용 XML 격리 및 실패 복구, VST3 번들 생성. <br> - **미실행 (Windows 환경 필요):** Windows MSVC 빌드, Windows REAPER 스캔·삽입·재생·저장/재열기·자동화·인스턴스 2개·에디터(`760×466`) 시각 레이아웃 확인. <br> - **미실행 (실제 오디오 인터페이스 / 청감):** Scarlett Solo 4세대(ASIO, Direct Monitor Off) 실연주, `Silk` 실제 베이스 청음·음량 정렬 비교, `Grain`/`Wood` 튜닝. |
| 후속 | 1) Windows 환경에서 `windows-msvc` / `windows-release` 빌드 및 REAPER 인수 시험 실행. <br> 2) `Silk` 출발값(`drive=0.32, blend=0.45, punch=0.30, harmonics=0.55, touch=0.65, lowProtect=140 Hz, bass=+1.5, contour=-1.5@420Hz Q=1.1, treble=+2.0`)을 실제 DI로 청음하고 튜닝. <br> 3) 2B단계(로컬 사용자 프리셋 저장·불러오기·브라우저) 착수 및 바이너리 배포 전 JUCE `9.0.7` EULA 양립성 확인. |

## 작업 중 발견·수정한 추가 버그

1. **DC 블로커 선형 위상차 예방(`PreampStage.h`)**: 비선형 포화 출력 전체에 5 Hz DC 블로커를 걸면 `30.87 Hz` 부근에서 소신호 위상차로 약 `-0.3 dB` 저역 감쇠가 발생할 수 있음을 설계 중 확인했다. 비선형 잔차(`driven - high`)에만 5 Hz HPF를 적용해 저역 위상 딥을 `-0.00059 dB`로 억제했다.
2. **오래된 메일박스 스냅샷 문제(`PluginProcessor.cpp`)**: 2A단계 첫 테스트에서 `selectFactoryPreset(1)` 직후 단일 파라미터(`bypass=1`)를 바꾼 뒤 `prepareToPlay()`를 호출했을 때, `prepareToPlay()`가 최신 `apvts_` 대신 `bundleMailbox_`에 남아 있던 이전 스냅샷(`bypass=0`)을 소비하던 문제를 발견했다. `prepareToPlay()`에서 오래된 메일박스를 비우고 최신 `apvts_`를 에폭 검증 하에 읽도록 수정했으며, `acquireAudioParameters()`도 진행 중인 벌크 쓰기가 없을 때는 최신 `apvts_` 값을 우선하도록 수정했다.
3. **테스트 감쇠 구간 조정(`DspCoreTests.cpp`)**: `test_stage2a_silk_block_invariance_and_nan_recovery`에서 `96 kHz` 기준 `2048`샘플 무음(`10.7 ms` 꼬리)이 5 Hz DC 블로커 시상수(`~31.8 ms`)보다 짧아 잔류 피크가 남던 문제를 `0.4 s`로 조정해 재검증했다.

## 해석 한계

- `test_silk_touch_dynamics_and_harmonics`와 `test_blend_zero_independence_and_low_end_phase_coherence`는 합성 순음/버스트 기반의 수치 검증이며, 실제 재즈·J-Pop 핑거 연주 DI에서의 터치감·배음 선호·저역 중심감을 대신하지 않는다.
- `test_plugin_realtime_state_switch_no_tearing_or_spike`와 `test_plugin_concurrent_prepare_and_ui_status_reads`는 일반 x86_64 2스레드 스트레스 시험이며, ThreadSanitizer(TSan) 실행이나 실제 DAW 오디오 스레드 드롭아웃 측정은 아직 수행하지 않았다.
- 5 Hz DC 블로커는 비선형 잔차에만 걸리므로 소신호 위상 영향은 없지만, `Silk` 구동 시 고레벨 직류 편차의 장기 감쇠 특성은 실제 베이스 DI 파형으로 추가 확인이 필요하다.
