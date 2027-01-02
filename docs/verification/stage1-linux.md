# Subtria 1단계 Linux 검증 기록

이 문서는 [제품 명세](../SPEC.md) 1단계 구현과 [검증 계획](../VERIFICATION.md)의 Linux 오프라인 실행 가능 항목을 기록한다.

## 결과 기록

| 항목 | 기록 내용 |
|---|---|
| 대상 | 기준 리비전 `cd5e40205b4b6764cdeed4c8825aab42d98fa631` 기반 작업 브랜치 `stage-1/minimal-vst3`. 1단계 최소 JUCE VST3 골격(`Input Trim`, `Output`, 전체 `Bypass`, 상태 저장/복원, 포스트 트림/출력 미터) 및 독립 C++20 DSP 코어 구현과 오프라인 회귀 검증. |
| 조건 | OS: Ubuntu 24.04 Linux x86_64. 컴파일러: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`. CMake: `3.28.3`, Ninja. JUCE 태그: `9.0.7` (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`, `FetchContent`). 빌드 종류: `dsp-only`(Release), `linux-release`(Release), `linux-debug`(Debug). 지원 채널 구성: `Mono→Mono`, `Stereo→Stereo`. 호스트·실제 오디오 인터페이스: 없음(오프라인 테스트 전용). |
| 재현 | 1) `cmake --preset dsp-only && cmake --build --preset dsp-only && ctest --preset dsp-only --output-on-failure -V` <br> 2) `cmake --preset linux-release && cmake --build --preset linux-release && ctest --preset linux-release --output-on-failure -V` <br> 3) `cmake --preset linux-debug -DSUBTRIA_JUCE_DIR=/home/antigravity/DeanBSKim/Subtria/build/linux-release/_deps/juce-src && cmake --build --preset linux-debug && ctest --preset linux-debug --output-on-failure -V` <br> 4) `ldd -r build/linux-release/Subtria_artefacts/Release/VST3/Subtria.vst3/Contents/x86_64-linux/Subtria.so` 및 `moduleinfo.json` 확인. |
| 관찰 | **실측값(Release 및 Debug 동일):** <br> - `subtria_dsp_tests`: **12/12 통과** (`dsp-only` 0.01s, `linux-release` 0.02s, `linux-debug` 0.06s) <br> - `subtria_plugin_tests`: **8/8 통과** (`linux-release` 0.04s, `linux-debug` 0.07s, Debug에서 JUCE `jassert`·누수 경고 없음) <br> - 기본 경로 임펄스/무음/-18 dBFS 사인파 최대 절대 오차: `0` (기대: `<= 1e-6`) <br> - Trim `+6 dB` / Output `-3 dB` (-18 dBFS 입력) 정상 상태 피크: `-15.0000 dBFS` (기대: `-15.0 ± 0.1 dB`) <br> - 포스트 트림 입력 미터 / 출력 미터(L): `-12.0000 dBFS` / `-15.0000 dBFS` <br> - 블록 크기 불변성(`1, 31, 32, 33, 64, 127, 512` 및 가변 블록, 정적/램핑): 최대 차이 `0.0000` (기대: `<= 1e-6`) <br> - 극단 게인(`+24/+24 dB`) 하 전체 Bypass 오차: `0.0000` <br> - Bypass 전환(5 ms 크로스페이드, 100 Hz 사인파) 최대 샘플 간 델타: `0.0033`, 정상 상태 Bypass 오차: `0.0000` <br> - VST3 산출물: `build/linux-release/Subtria_artefacts/Release/VST3/Subtria.vst3/Contents/x86_64-linux/Subtria.so` (`13,013,680` bytes), `Contents/Resources/moduleinfo.json` 생성 확인(`Name: "Subtria"`, `Vendor: "Subtria"`, `Version: "0.1.0"`, `SDKVersion: "VST 3.8.0"`, `Sub Categories: ["Fx", "Dynamics"]`). <br> - `ldd -r`: 미해결 심볼 없음(표준 Linux 시스템 라이브러리만 링크). <br> - 컴파일 경고: Subtria 코드 내 `-Wfloat-equal` 3건(`Parameters.h:48`, `Parameters.h:67`, `SmoothedValue.h:49`) — JUCE 권장 경고 플래그가 추가한 것으로, 정확한 `0.0f` 패스트패스 및 동일 타깃 스킵을 위한 의도적 비교. JUCE 자체 경고 2건(`juce_LookAndFeel_V2.cpp`, `juce_XWindowSystem_linux.cpp`). |
| 판정 | - **통과 (Linux 오프라인):** 기본 경로, 게인, 채널 격리/버스 검증, 블록 크기 불변성, 전체 Bypass 및 `processBlockBypassed`, NaN/Inf/서브노멀 방어 및 복구, 상태 저장/복원·손상 입력 방어, 멀티 인스턴스 격리, VST3 번들 및 `moduleinfo.json` 생성. <br> - **미실행 (Windows 환경 필요):** Windows MSVC 빌드(`windows-msvc` 프리셋), Windows REAPER 스캔·삽입·재생·정지·재개·프로젝트 저장/재열기·자동화 왕복·창 개폐·인스턴스 2개 테스트. <br> - **미실행 (실제 오디오 인터페이스 필요):** Scarlett Solo 4세대(Focusrite ASIO, Direct Monitor Off) 실연주 모니터링, 버퍼/드롭아웃/지연 실측. <br> - **미실행 (청감):** 1단계는 선형 경로 전용이므로 음색/터치/위상 청음 실험은 2단계 대상. |
| 후속 | 1) Windows 환경에서 `windows-msvc` / `windows-release` 프리셋으로 빌드하고 REAPER 인수 시험(`docs/VERIFICATION.md` 첫 인수 시험 표) 결과를 별도 기록. <br> 2) 컴파일된 바이너리를 외부 배포하기 전에 JUCE `9.0.7` EULA가 Subtria 배포 제한(`LICENSE.md`)과 양립 가능한지 확인. <br> 3) Linux 선택적 X11 헤더(`libxrandr-dev`, `libxinerama-dev`, `libxcursor-dev`, `libxi-dev`)가 없는 환경에서는 CMake가 해당 `JUCE_USE_*` 플래그를 자동으로 `0`으로 끄도록 구성됨; 데스크톱 Linux GUI 배포 시 해당 헤더를 설치해 빌드 검증 권장. <br> 4) 다음 개발 단계는 2단계(Silk 프리앰프, Drive/Blend, EQ) 착수. |

## 시험별 세부 결과

### `subtria_dsp_tests` (12/12 통과, JUCE 미의존)
1. `test_default_path_impulse_identity` — `max_abs_err=0`
2. `test_default_path_silence_identity` — `max_silence_peak=0`
3. `test_default_path_sine_minus18dbfs_identity` — `max_abs_err=0`
4. `test_gain_trim_plus6_output_minus3` — `stereo_steady_peak_dbfs=-15.0000`
5. `test_channel_isolation_mono_and_stereo` — 통과
6. `test_block_size_invariance_static_and_ramping` — `worst_static_diff=0.0000`, `worst_ramp_diff=0.0000`
7. `test_bypass_exact_identity_under_extreme_gain` — `bypass_max_abs_err=0.0000`
8. `test_bypass_transition_smooth_no_click` — `transition_max_delta=0.0033`, `steady_bypass_err=0.0000`
9. `test_delay_line_alignment_zero_and_nonzero` — 통과
10. `test_nan_inf_sanitization_and_recovery` — 통과
11. `test_sample_rate_change_and_reset_recovery` — 통과
12. `test_meter_post_trim_and_output_readings` — `meter_in_post_trim_L=-12.0000dBFS`, `meter_out_L=-15.0000dBFS`

### `subtria_plugin_tests` (8/8 통과, 헤드리스 JUCE)
1. `test_plugin_metadata_and_bypass_parameter` — 통과
2. `test_plugin_supported_and_rejected_bus_layouts` — 통과 (`Mono→Mono`, `Stereo→Stereo` 허용; Disabled, 비대칭, LCR, Quad, 5.1, 7.1 거부)
3. `test_plugin_default_path_and_gain_processing` — `plugin_stereo_gain_peak_dbfs=-15.0000`
4. `test_plugin_bypass_and_processBlockBypassed` — 통과
5. `test_plugin_state_save_restore_roundtrip` — 통과 (`prepareToPlay` 이후 복원 시 즉시 스냅 및 자동화 왕복 확인)
6. `test_plugin_state_corrupted_and_invalid_inputs` — 통과 (null/빈값/손상 데이터/잘못된 루트 태그/`NaN`/범위 초과/누락 파라미터)
7. `test_plugin_multiple_instances_isolated` — 통과
8. `test_plugin_variable_blocks_and_sample_rate_switches` — `plugin_worst_block_diff=0.0000`

## 해석 한계

- 오프라인 테스트는 수치 정확성, 실시간 경로 구조(콜백 내 할당·락 미사용), 상태 복원 직렬화 로직을 검증하며, 실제 호스트 스케줄링·UI 렌더링·Windows VST3 로더 호환성·ASIO 드라이버 지연을 대신하지 않는다.
- `PluginEditor`는 창 수명 동안에만 30 Hz 타이머로 피크 미터를 읽고 닫힐 때 정지하도록 작성되었으나, 실제 X11/Windows 창 개폐 및 시각적 레이아웃 점검은 미실행 상태다.
- `subtria_dsp`의 C++ 코어에는 힙 할당/락/파일 I/O/로그 호출이 `process()` 내에 존재하지 않음을 코드로 확인했으나, Linux/Windows 실시간 스레드 프로파일링(xrun/드롭아웃 측정)은 아직 수행하지 않았다.
