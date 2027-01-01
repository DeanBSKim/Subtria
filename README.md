# Subtria

[1단계 구현 리뷰](docs/STAGE1_REVIEW.md) · [프리셋과 공연장 보정 계획](docs/SPEC.md#프리셋과-공연장-보정)

연주 강도에 따라 배음이 살아나고 저역의 중심이 유지되는 베이스 프로세서를 만든다.
첫 대상은 Windows REAPER에서 사용하는 단일 VST3 플러그인이다. AU는 이후에 검토한다.

- [Subtria Specification v2.0](docs/SPEC.md)에서 제품 범위와 첫 구현 단위를 확인한다.
- [검증 계획](docs/VERIFICATION.md)에서 재현 절차, 청음 실험과 기록 양식을 확인한다.
- [작업 지침](AGENTS.md)에서 구현과 검토의 역할을 확인한다.
- [1단계 Linux 검증 기록](docs/verification/stage1-linux.md)에서 최신 오프라인 빌드·테스트 결과를 확인한다.

## 현재 구현 상태 (1단계)

**구현 완료 (Linux 오프라인 검증 통과)**
- JUCE 의존성이 없는 순수 C++20 DSP 코어(`src/dsp/`): `Input Trim`(`-24..+24 dB`), `Output`(`-24..+24 dB`), 지연 보정·클릭 방지 전체 `Bypass`, 블록 크기 불변 선형 스무딩, NaN/Inf/서브노멀 차단, 락프리 포스트 트림 입력·출력 피크 미터.
- 단일 VST3 플러그인(`src/plugin/`): JUCE `9.0.7`(CMake `FetchContent`, 저장소 미포함), `Mono→Mono` 및 `Stereo→Stereo` 구성 지원, VST3 `kIsBypass` 연동(`getBypassParameter()`), 버전 관리 및 값 검증이 포함된 XML 상태 저장/복원, 30 Hz UI 전용 미터를 갖춘 최소 에디터.
- 오프라인 테스트(`tests/`): 순수 DSP 테스트 12건(`subtria_dsp_tests`) 및 헤드리스 JUCE 플러그인 테스트 8건(`subtria_plugin_tests`).

**미실행 / 남은 목표**
- Windows REAPER 실제 로드·재생·재열기·자동화·인스턴스 2개·GUI 개폐 및 Scarlett Solo 4세대(ASIO) 실연주 검증은 Windows 환경이 없어 미실행 상태다.
- Silk 프리앰프, Drive/Blend, EQ(2단계), 컴프레서(3단계), 추가 음색/그래프/Inspector/프리셋(4단계)은 아직 구현하지 않았다.
- 바이너리 재배포 전에 JUCE `9.0.7`의 별도 라이선스(EULA)가 Subtria 배포 조건과 맞는지 최종 확인해야 한다.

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
