# RAVS 실험 결과 및 검증 이력

> 현재 기준: AMR v0.2.1 (2026-12-07). [05: 시각 완화 기준선](05_TX_Recovery.md), [07: AMR 현행 사양](07_AMR_PlayDemo.md). 아래 이전 버전의 명령과 수치는 역사적 기록이며 최신 추가 절을 우선한다.


기준일: 2026-12-06 · 기준 구현: v2.4.2 · 다음 개발: v3.0 (계획)

**관리 규칙 (누적형)**: 기존 버전 내용은 삭제하거나 최신 내용으로 덮어쓰지 않는다. 새 버전이 나오면 파일 끝에 `## vX.Y.Z — 제목`을 추가하고, 그 아래 `### 변경 사항 / 검증 / 결정` 등 필요한 항목을 작성한다. 오기 수정은 해당 버전 아래 정정 근거를 남기거나 최신 버전의 정정 항목에 기록한다. 구현, 실측, 오프라인, 제안 및 미검증을 명시한다. 원본 문서에 적힌 과거 시점의 미검증/예상/권장 문구는 당시 상태를 나타내며 최신 상태와 혼동하지 않는다. 원본의 프로젝트 상대 경로는 프로젝트 루트 기준이며, 이 통합 파일의 위치에서 링크가 직접 연결되지 않을 수 있다.

오프라인 재생·합성 테스트와 실제 PIE 실측을 구분하여 버전별로 기록한다. 각 실험 세션의 결과는 직접 비교와 간접 비교를 구분한다.

관련 문서: [00 RAVS 이전 연구 및 기준선 기록](00_Pre_RAVS_Research.md) · [01 RAVS 개발 및 알고리즘 변경 이력](01_Development_History.md) · [02 RAVS 실행 및 실험 가이드](02_Experiment_Guide.md) · [04 RAVS 연구 계획 및 후속 개발 이력](04_Research_Roadmap.md)


---

## v1.0 — R0–R6 캐릭터 보정

> 출처: `RAVS_v1_guide.md`.

### 상태

- UE 5.8 `AIReplication.zip` 기반 프로젝트 변경 초안. 엔진 소스 수정 없음.
- 엔진 독립 C++17 코어 컴파일 및 합성 테스트 통과. 기존 로그 18회 재생, 6개 모드 108회, R5 파라미터 81개 × 18회(1,458회) 평가 완료.
- 이 환경에 UE Editor/UBT가 없으므로 Unreal C++ 빌드, PIE 및 실제 카메라/충돌 결과는 미검증. 먼저 컴파일 및 소규모 G 비교를 확인해야 한다. 아래 수치는 실시간 게임 성능이 아닌 로그 재생 결과다.

### 오프라인 검증

원본 Trials.zip의 `E2A1801E4D7D93BC3B6C1BA15E04D548/samples.csv`만 사용 (Smoothing ON + Visual camera). 첫 2회씩 튜닝, 세 번째씩 holdout. 반복 분리는 조건별 시행 순서 기준. 2.4~5.5초, 0<dt<.05s. 샘플 간 카메라 최대 XY 이동 거리, 속도/가속도 p99, 역방향 거리, 추가 오프셋 및 root gap 기록. 카메라 계산은 원본 카메라에 코어 XY 오프셋을 더한 근사치. 카메라 충돌, 실제 tick ordering, 렌더링/입력 반응, network feedback 재현 불가. 샘플 시간은 wall clock이며 실제 engine delta time과 다를 수 있다. 원본 샘플 간격은 대략 8.3ms. 단순 최대 이동 거리/가속도는 FPS에 민감하다.

| 조건 | R0 | R3 | R5 | R6 후보 (cm, 3회 중앙값) |
|---|---:|---:|---:|---:|
| N0_A000 | 4.176 | 4.176 | 4.176 | 4.176 |
| N0_A180 | 4.179 | 4.179 | 4.179 | 4.179 |
| TX0500_A000 | 12.50 | 12.50 | 12.50 | 12.50 |
| TX0500_A180 | 12.50 | 10.62 | 10.60 | 10.44 |
| BOTH0500_A180 | 79.16 | 15.86 | 16.08 | 14.37 |
| TX1200_A180 | 187.50 | 112.58 | 112.58 | 112.58 |

Holdout: TX500/180 20.834 -> 9.945; BOTH500/180 79.165 -> 17.968; TX1200/180 187.504 -> 99.837cm. TX500 straight unchanged. Normal six trials accepted=0; maximum additional offset=178.793cm; all final offsets=0. Native gap max=384cm remains. R6 candidate not guaranteed optimal; narrow same-session split and small n. R3/4 may be preferable if full safety filters worsen motion; decide after PIE.

81 configurations: cap [120,180,240], time multiplier [.75,1,1.25], threshold [10,12,18], accel [6000,12000,24000]. Score = mean paired peak camera ratio + .35 mean paired p99 accel ratio + .12 mean max extra offset/180 + 2 normal false positive fraction. Only repeats 1/2 for selection; repeat 3 for holdout. R6 best training score .984668. Objective weights are research choices, not established perceptual thresholds. No new online/network trials run here.

Reproduce (Python numpy/pandas, g++ C++17):
```
python Tools/Ravs/replay.py <extracted Trials/E2.../samples.csv> Tools/Ravs/results
```
`results/ablation_trials.csv`, `ablation_medians.csv`, `sweep_rank.csv`, `sweep_trials.csv`, `best_trials.csv` contain detailed results. Core tests run first; synthetic constant movement, gate, cap, convergence and sustained rollback at 30/60/120/240Hz.

### 실제 결과와 제작 당시 검증 구분

이 버전의 원문 수치는 오프라인 재생이다. 이후 실제 Full Suite는 v1.1에서 실행했다. 초기 54회 원인 진단의 상세 근거는 `00_Pre_RAVS_Research.md`를 참조한다.


---

## v1.1 — 자동 PIE Full Suite

> 출처: `RAVS_v1_1_auto_suite.zip / docs/Ravs/AutoSuite.md`.

### 검증과 한계

- 기존 ON+Visual 실험 CSV(18회)에 gate를 독립 Python 계산으로 적용하여 6/6 조건 통과 확인. `baseline_gate_replay_check.csv`는 새 PIE 결과가 아닌 원본 로그의 재검사입니다.
- 원본 matrix plan을 독립 C++17로 컴파일하여 18+560회, 각 모드/조건 5회 검증.
- UE 5.8 API 문서 확인 및 기존 source 기준 상태 전이 검토. 이 환경에 UE Editor/UBT가 없어 이번 증분 C++의 실제 컴파일 및 PIE 실행은 미검증입니다. 기존 v1의 빌드 성공은 이번 패치까지 검증한 것은 아닙니다.
- 실험 창의 시각적 애니메이션/마우스 반응/벽·Enemy·전투 및 입력 지연의 주관적 검증은 자동화하지 않았습니다. FPS 변화는 최대 변위 비교에 영향을 줍니다. gate가 실패해도 알고리즘이 나쁘다는 뜻은 아닙니다. 전체 log를 분석해야 합니다.
- UE 크래시/강제 종료는 종료 handler가 실행되지 않을 수 있습니다. status=running이면 미완료로 취급. 자동 재시도 및 resume 없음. 일반 수동 G/L은 기존 저장 경로 사용.

### 후속 실측 기록

578회 전체 실행(18회 기준 + 560회 매트릭스), 약 92분으로 기록되어 있다. 후속 연구 보고서와 이전 대화 기록에 따른 값이며, 해당 세션의 전체 원본 로그는 현재 통합 입력에 별도로 남아 있지 않아 재집계하지 않았다. 이후 Fast/Micro/Nano로 축소했다.


---

## v1.2 — 수동 Interactive Demo

> 출처: `RAVS_v1_2_guide.md`.

### 검증 및 한계

- 기존 v1.1 소스와 비교하여 핵심 자동 실험 함수 14개 및 Pawn/완화 코어/컴포넌트 파일의 동일성을 확인했습니다. 자동 실험 진입과 공유 세션 시작 로직은 수동 기능 격리를 위해 수정되었습니다.
- 수동 손실 선택, 기존 손실 정책, R0~R6 순환 계산의 실제 소스 표현식을 추출하여 독립 C++17 컴파일 및 테스트를 통과했습니다. `InteractiveDemoValidation.txt` 참고.
- 이 환경에는 Unreal Engine 5.8 UBT/UHT/Editor가 없습니다. 전체 프로젝트 빌드, 키 매핑, 카메라, 네트워크, HUD 및 로그 생성의 실제 PIE 동작은 미검증입니다. Blueprint 수정이나 RAVS v2 알고리즘 변경은 포함하지 않습니다. 벽/전투/점프의 안전성은 아직 별도 검증 대상입니다.

### 원본 독립 검증 기록

출처: `RAVS_v1_2_interactive_demo.zip / docs/Ravs/InteractiveDemoValidation.txt`

```text
PASS: 14 automatic runner functions byte-identical; MoverPawn and all 3 mitigation files byte-identical.
PASS: source checks for demo/suite isolation, manual teardown and telemetry branches.
PASS: extracted C++ policy expressions compiled and ran: 6 durations, TX/RX/BOTH and legacy both, 14 cyclic mode transitions.
NOT TESTED: UE 5.8 UHT/UBT compilation, editor launch, runtime input/camera/network/HUD/CSV behavior.
```


---

## v1.2.1 — 빌드 핫픽스

> 출처: `RAVS_v1_2_1_build_hotfix.zip 및 이전 빌드 오류 기록`.

### 검증 범위

핫픽스는 빌드 문제 해결용이다. 별도 성능 실험 결과를 기록하지 않는다. 이후 버전의 사용자 PIE 로그로 연구가 계속 진행되었다.


---

## v2.0 — R7–R10 및 Fast/Detail

> 출처: `RAVS_v2_guide.md`.

### 오프라인 재생 (선택)

원본 Trials.zip의 RAVS/samples.csv 중 R0 6조건×5반복(30회)으로 카메라 XY에 추가 오프셋을 합산한 근사. 충돌, 실제 카메라 및 애니메이션을 재시뮬레이션하지 않는다. 108개 후보 ×30회, R0/R6/R7/R8/R9 별도 재생. 선정용 반복 1~3에서 점수=0.65*peak/R0peak+0.25*jerk/R0jerk+0.10*offset/180, 심각한 세 조건의 중앙 peak가 R6의 1.2배 이내인 후보 중 최저 점수 선정. 기준을 탐색 도중 추가했으므로 반복 4~5는 탐색적 재확인이지 독립 검증이 아니다. 결과: R10은 R6보다 일부 조건에서 양호하지만 TX1000 등에서 악화. 따라서 기본 후보일 뿐 확정하지 않는다.

```
g++ -std=c++17 -O2 Tools/Ravs/replay_v2.cpp -o replay_v2
./replay_v2
python Tools/Ravs/replay_v2_search.py Trials.zip ./replay_v2 --out replay_results
```

### 검증 및 제한

C++ 독립 테스트: R7~R10×30/60/120/240Hz, 정상 이동 무개입, 연속 롤백 오프셋 제한, 수렴/잠금 해제, native gap 예산, 54/180 조합 균형. R0~R6 변경 전후 합성 14,000 스텝 일치. 이전 560회 분석 스크립트 검증. UE 5.8 빌드/PIE는 현 환경에서 실행하지 못했으므로 신규 코드의 통합 검증이 필요하다. 시간은 기존 로그 중앙값 (7.504+2.031초)*시행수로 계산한 추정치. 로그 경량화의 시간 효과는 미측정. 수동 전환 시 기존 대기/잔여 오프셋 제한 유지.

### 후속 PIE 실측 결과

실측: 54회 · 약 8분 35초. 출처: `RAVS_v2_fast_trial_analysis.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| N0_A180 | R0 | 4.28 | 528.8 | 15,917.1 | 3,859,260.4 |
| N0_A180 | R6 | 4.17 | 528.0 | 16,378.4 | 4,000,789.7 |
| N0_A180 | R10 | 4.17 | 529.9 | 16,590.6 | 3,964,930.8 |
| TX0250_A180 | R0 | 12.50 | 538.2 | 75,928.5 | 12,491,512.2 |
| TX0250_A180 | R6 | 7.26 | 568.5 | 106,703.4 | 14,410,489.7 |
| TX0250_A180 | R10 | 6.78 | 536.5 | 92,087.7 | 12,930,852.0 |
| TX0500_A090 | R0 | 9.32 | 1,211.8 | 118,406.1 | 19,259,073.7 |
| TX0500_A090 | R6 | 9.32 | 1,208.3 | 119,194.3 | 19,148,619.1 |
| TX0500_A090 | R10 | 9.32 | 1,200.9 | 119,720.2 | 18,954,703.1 |
| BOTH0500_A180 | R0 | 79.17 | 1,628.2 | 239,409.0 | 45,881,759.2 |
| BOTH0500_A180 | R6 | 13.59 | 1,308.4 | 128,193.1 | 23,654,434.2 |
| BOTH0500_A180 | R10 | 11.58 | 1,178.6 | 116,597.3 | 18,673,737.9 |
| TX1000_A180 | R0 | 112.50 | 1,627.4 | 338,847.3 | 39,370,316.4 |
| TX1000_A180 | R6 | 25.09 | 1,547.7 | 137,909.1 | 31,840,419.0 |
| TX1000_A180 | R10 | 25.08 | 1,357.7 | 130,677.9 | 31,190,790.7 |
| TX1200_A180 | R0 | 183.34 | 1,607.9 | 386,551.3 | 66,071,749.6 |
| TX1200_A180 | R6 | 138.46 | 1,591.4 | 145,192.7 | 43,515,037.7 |
| TX1200_A180 | R10 | 119.33 | 1,468.8 | 156,112.7 | 39,726,744.3 |


---

## v2.1 — R11 및 Micro

> 출처: `RAVS_v2_1_guide.md`.

### 오프라인 검증과 한계

최신 v2 Fast Trials.zip의 R0 18회 로그로 36개 후보×18회=648회 재생. 앞 2회/조건을 선정, 3번째 1회/조건을 확인. 별도 R0/R10 재생 36회. 선정 점수는 조건별 동일 가중치, peak 50%, jerk 20%, accel 15%, extra offset 15%. 필터: 심각 3조건 peak R10 대비 1.15배 이하, TX250 offset 30cm 이하, 90도 peak 1.05배 이하(선정 데이터). 12개 후보 통과, 최저 점수 (floor=10, small budget=35, severe soft start=.98, small time=.8). heldout 90도 최대 이동량 9.32→9.32cm, 수용 보정 0→10, jerk +14.7%. TX250 peak 6.10→6.31cm, extra 26.58→25.70cm; TX1200 peak 108.30→108.30cm. BOTH500 peak 12.33→9.94cm, TX1000 44.27→42.48cm. R11은 아직 최종 개선으로 확정할 수 없음. 재생은 R0 카메라 XY+추가 오프셋으로 근사하며 실제 UE tick/collision/camera를 재현하지 않음. 단일 holdout 반복이라 통계 검정 불가. 실제 Micro로 검증.

### 검증 상태

UE 독립 C++ 합성 테스트 20 mode/rate 조합, 계획 54/180/24/54 검증. 기존 R0~R10의 기존 출력 필드 22000스텝 동일. R11 임의 입력 16000스텝에서 수평 gap/offset/episode budget 제한 확인. 새 분석기는 기존 54회 로그와 별도의 24회 합성 파서 fixture로 검증. 신규 UE 빌드 및 실제 PIE는 미검증. 3회 반복은 스크리닝이며 충돌/전투/점프 및 통계적 성능 증명은 별도.

### 후속 PIE 실측 결과

실측: 24회 · 약 3분 49초. 출처: `RAVS_v21_micro_trial_analysis.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| N0_A180 | R10 | 4.17 | 532.9 | 17,220.9 | 3,924,001.2 |
| N0_A180 | R11 | 4.18 | 530.5 | 17,492.9 | 4,117,580.3 |
| TX0250_A180 | R10 | 6.58 | 559.7 | 87,815.2 | 13,314,337.3 |
| TX0250_A180 | R11 | 7.59 | 593.9 | 99,465.4 | 13,524,019.8 |
| TX0500_A090 | R10 | 9.32 | 1,224.0 | 123,990.7 | 19,137,368.0 |
| TX0500_A090 | R11 | 9.78 | 1,211.1 | 118,893.4 | 21,818,064.5 |
| TX1200_A180 | R10 | 132.00 | 1,502.5 | 166,282.0 | 38,245,855.4 |
| TX1200_A180 | R11 | 132.00 | 1,462.4 | 161,504.8 | 68,773,022.8 |


---

## v2.2 — R12 독립 카메라

> 출처: `RAVS_v2_2_guide.md`.

### 검증 및 재생

Linux g++ C++17 독립 테스트: 30/60/120/240Hz 정상 입력 무개입, 큰 보정 상쇄, 상한, 수렴, 이미 기본 카메라에서 상쇄된 보정 무개입, 충돌 시 오프셋 제거 상태; 6가지 실험 계획 조합 수 및 R10/R12 20,000 스텝 출력 동일성; 이전 R0~R11 24,000스텝 출력 동일성 별도 확인. UE 전체 컴파일 및 실제 PIE는 아직 미검증.

```
g++ -std=c++17 -O2 Tools/Ravs/replay_v22.cpp -o replay_v22
./replay_v22
python Tools/Ravs/replay_v22.py <old_RAVS/samples.csv> ./replay_v22 <output-dir>
```
기존 Micro R10 12회 로그 재생, 27개 조합(임계값 24/36/60cm, 상한 100/150/180cm, 수렴 .3/.4/.5초), 총 324회 재생. 초기 preset 24/150/.4는 180cm 후보보다 작은 카메라 분리 상한을 유지하기 위한 개발 선택. TX1200 3회 기존 132.00cm 중앙값 → 근사 34.29cm (74.0% 감소), 재생 최악 47.87cm, 정상/250ms/90°에서는 무개입. 기존 자료에 BOTH 조건 없음. 충돌 및 실제 카메라 호출 순서, 실제 플레이어 체감 미포함. 독립 holdout 아님. 재생 자료 Tools/Ravs/results_v22 포함.

### 후속 PIE 실측 결과

실측: 24회 · 약 3분 49초. 출처: `RAVS_v22_analysis/live_medians.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| N0_A180 | R10 | 4.19 | 531.4 | 17,637.7 | 4,196,397.9 |
| N0_A180 | R12 | 4.17 | 536.1 | 18,356.1 | 4,539,701.0 |
| TX0500_A090 | R10 | 9.32 | 1,213.0 | 121,385.0 | 17,936,019.8 |
| TX0500_A090 | R12 | 9.32 | 1,219.0 | 111,889.4 | 17,650,120.4 |
| BOTH0500_A180 | R10 | 11.86 | 1,207.0 | 124,211.2 | 22,753,416.7 |
| BOTH0500_A180 | R12 | 11.91 | 1,188.2 | 124,394.6 | 27,256,686.2 |
| TX1200_A180 | R10 | 105.28 | 1,511.7 | 168,760.9 | 46,193,425.7 |
| TX1200_A180 | R12 | 40.63 | 2,081.6 | 142,750.8 | 32,258,067.8 |


---

## v2.3 — R13 Quintic 복구

> 출처: `RAVS_v2_3_guide.md`.

### Offline replay

C++17 (g++/clang++ 또는 호환 툴체인), Python 3 + numpy/pandas 필요. 아래 예시는 프로젝트 루트에서 bash 기준.
```
g++ -std=c++17 -O2 Tools/Ravs/replay_v23.cpp -o replay_v23
./replay_v23
g++ -std=c++17 -O2 Tools/Ravs/test_v23_stress.cpp -o test_v23_stress
./test_v23_stress
python Tools/Ravs/replay_v23.py path/to/RAVS/samples.csv ./replay_v23 path/to/replay_results
python Tools/Ravs/analyze_v23.py path/to/GUID --out path/to/live_analysis
```
24회 R10/R12 기반 카메라 로그 21,596개 샘플의 동일 입력 비교: recovery 3 × threshold 3 × cap 5 × duration 4 × speed 4 = 720조합, 17,280 trial replays. 이전 R12는 실제 camera eligibility가 기록되지 않아 최근 rollback 및 safety flags로 추정. 회전/충돌/엔진 실행 재현 아님. TX1200만 실제 카메라 보정 발생하는 조건이었고 TX1000 신규 검증 필요.
- 첫 두 반복(R10/R12 각각) severe 로그 4회에서 평균 상대 점수: peak 30%, jerk 20%, speed 20%, accel 15%, mean offset 7.5%, active duration 7.5%. 전체 24회의 safety/quiet gate 사용. train severe 개별 peak ratio <=1.15, speed <=1.10. R12 대비 1보다 낮은 점수 선호. 새 복구 후보 최상위 0.852283. 마지막 반복 2회의 severe 지표는 랭킹에서 제외했지만 safety gate에 포함. 완전히 독립된 검증 아님.
- results_v23/grid_trials.csv (모든 조합), ranking.csv, selected_trials.csv, preset_comparison.csv. 동일 150cm 비교와 cap만 180cm인 비교로 효과 구분. 재생 모델에서 180cm quintic 선택. 복구 오프셋 평균값은 증가하므로 체감과 거리 안전 검증 필수.
- 2.4~5.5s 구간에서 수평 peak/P99 speed, accel, jerk 계산. active_s는 전체 offset >0.25cm 샘플 시간 합, mean_offset는 시간 가중 평균. 데이터 미분은 프레임 간격과 정밀도에 민감.

### 후속 PIE 실측 결과

실측: 12회 · 약 1분 54초. 출처: `RAVS_v23_analysis/medians.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| TX1000_A180 | R12 | 14.38 | 1,453.2 | 128,819.8 | 22,291,283.6 |
| TX1000_A180 | R13 | 14.80 | 1,430.4 | 132,170.7 | 28,941,027.1 |
| TX1200_A180 | R12 | 35.29 | 2,029.4 | 126,585.4 | 30,519,944.9 |
| TX1200_A180 | R13 | 18.97 | 1,998.0 | 141,516.5 | 28,607,789.3 |


---

## v2.4 — R14 Motion-Aware 복구

> 출처: `RAVS_v2_4_guide.md`.

### 오프라인 탐색 (Trials_v2_3.zip, 12 trials / 10,797 samples)

Measured base_camera, visual, reported velocity and measured camera_correction_eligible, using sample dt. 144 R14 presets (6 speed budgets 1000/1200/1400/1600/1800/2000, 4 target times .35/.4/.5/.6, 3 replan accel 2000/6000/12000, 2 recovery speed 800/1200) + 4 ablations (exponential 150/180, quintic 150/180), 1776 replays total. Threshold 24 and R14 cap 180 fixed. Objective weights: peak .30, jerk .20, speed .20, accel .15, mean offset .075, active duration .075. Each metric divided by same-trial R13 replay. Repeat 1/2 train (8 runs), repeat 3 held-out metrics (4 runs; safety checks use all). Training per-trial peak <=1.15, speed <=1.10, jerk/accel <=1.20 of R13, all runs final <=.25 cm and max offset <=180cm. These are provisional screening criteria, not production guarantees. All 144 candidates passed; best score .974626 vs R13=1, so improvement modest.

Selected: cap 180, target .35s, max recovery speed 1200, budget 1600, replan acceleration estimate cap 2000. Holdout medians (two input runs per condition; both logged R12 and R13 bases):
|Condition|R13 peak / R14 (cm)|R13 speed / R14 (cm/s)|R13 active / R14 (s)|R13 mean offset / R14 (cm)|
|---|---:|---:|---:|---:|
|TX1000|14.50 / 14.46|1428.00 / 1450.96|.371 / .330|1.188 / 1.100|
|TX1200|18.93 / 18.50|1909.81 / 1600.00|.400 / .516|4.930 / 6.791|
At TX1200, P99 accel 134587 ->129690, jerk 29.543M ->26.934M. Higher mean offset and longer duration tradeoff. Active time = sum of sample dt with offset >.25 cm; not necessarily first-to-last episode span. No collision re-simulation or camera dt exact reconstruction. Training score modest; no normal/small/wall data in this archive. The four held-out rows are not statistically sufficient and the all-run safety gate uses them. Do not claim live R14 performance.

### Reproduce / test

From project root (C++17 compiler; Python pandas/numpy):
```
g++ -O2 -std=c++17 Tools/Ravs/test_v24.cpp -o test_v24
./test_v24
g++ -O2 -std=c++17 Tools/Ravs/replay_v24.cpp -o replay_v24
python Tools/Ravs/replay_v24.py /path/to/RAVS/samples.csv ./replay_v24 Tools/Ravs/results_v24
python Tools/Ravs/analyze_v24.py /path/to/run --out analysis_v24
```
On Windows use corresponding compiler/exe paths. Replay requires measured eligible column (v2.3+ R12/R13 logs); for screening use the supplied Nano data, not arbitrary old logs. Analysis supports old profiles and new V24 profiles. Paired by condition/repeat is ordinal matching, not deterministic identical network trace. Results files include full grid, ranking, selected trials, held-out ablation medians. C++ test passed profiles 1–12, frozen R12/R13 50k steps each, R14 50k variable dt steps (45,075 nonaccept recovery/idle checks, 4,295 budget-limited), 4 tick rates, R10/R14 character core parity 20k. Existing v2.3 Nano logs analyzed successfully by new script. Unreal compilation and actual R14 PIE not checked.

### 후속 PIE 실측 결과

실측: 12회 Nano · 약 1분 54초. 출처: `RAVS_v24_analysis/live_medians.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| TX1000_A180 | R13 | 14.02 | 1,393.0 | 127,797.8 | 21,896,705.5 |
| TX1000_A180 | R14 | 13.33 | 1,434.9 | 134,577.4 | 28,126,531.9 |
| TX1200_A180 | R13 | 19.83 | 1,950.3 | 133,750.5 | 29,032,786.3 |
| TX1200_A180 | R14 | 15.48 | 1,663.3 | 128,341.0 | 25,603,417.5 |


---

## v2.4 (Micro 회귀 검증) — 동일 코드의 후속 실행

> 출처: `RAVS_v241_analysis 및 기존 실험 기록`.

### 실제 PIE 회귀 결과

실측: 24회 Micro · 약 3분 49초. 출처: `RAVS_v241_analysis/live_medians.csv`. 시행별 분석 CSV는 조건/모드별 중앙값으로 재집계하고, 기존 중앙값 CSV는 그대로 사용했다. 수치는 표시 반올림이며 미분 방법은 해당 버전 분석 정의에 따른다.

| 조건 | 모드 | 최대 이동 (cm) | P99 속도 (cm/s) | P99 가속도 (cm/s²) | P99 Jerk (cm/s³) |
|---|---:|---:|---:|---:|---:|
| N0_A180 | R13 | 4.17 | 528.6 | 17,805.3 | 4,059,094.6 |
| N0_A180 | R14 | 4.17 | 531.5 | 17,013.9 | 4,273,844.0 |
| TX0500_A090 | R13 | 9.32 | 1,217.4 | 110,727.7 | 17,780,141.8 |
| TX0500_A090 | R14 | 9.32 | 1,218.3 | 122,226.5 | 19,157,732.5 |
| BOTH0500_A180 | R13 | 11.31 | 1,194.2 | 108,540.2 | 16,680,956.6 |
| BOTH0500_A180 | R14 | 12.48 | 1,224.0 | 132,349.0 | 27,327,167.2 |
| TX1200_A180 | R13 | 18.45 | 1,943.5 | 132,966.4 | 24,123,285.3 |
| TX1200_A180 | R14 | 17.73 | 1,675.0 | 144,915.4 | 29,295,269.0 |


---

## v2.4.2 — 최종 90회 종합 검증

> 출처: `RAVS_v2_4_2_guide.md`.

### 검증 및 한계

- 변경 소스는 RavsFocusedPlan.h, LocalRubberbandComparisonSubsystem.cpp/.h(주석 포함) 3개입니다. R0~R14 코어 및 Pawn 파일은 패치에 포함하지 않아 기존 파일을 그대로 사용합니다.
- C++17 일정 테스트: 기존 1~12 프로필 588개 슬롯 동일, 새 프로필 90개 슬롯, 30개 셀 각각 3회, 실제 MatrixPlan의 6개 조건의 손실 방향/시간/각도 확인, 각 셀 모드 순서 위치 3종 확인.
- 실제 v2.4 Micro 24회 로그를 새 분석기로 재분석하여 coverage valid=True 확인. 90회 테스트는 기존 샘플을 복제하고 조건 라벨을 바꾼 합성 fixture로 분석 경로만 검증했습니다. 합성 지표는 성능 결과가 아닙니다. 1회 완료 이벤트 누락 시 오류 검출 확인.
- UE 5.8 전체 빌드 및 새 90회 PIE 실측은 제작 환경에서 실행하지 못했습니다. 사용자가 빌드/실행 후 확인해야 합니다.
- 조건당 3회는 빠른 종합 비교이며 통계적 유의성이나 최악 상황 보장에 충분하지 않습니다. P99 미분은 샘플 dt와 위치 기록 정밀도에 영향을 받습니다. 정상/중간/심각 조건, 오프셋·수렴 시간·속도·Jerk·안전 제한을 함께 검토하고 R13/R14 중 후보를 선정합니다. 장애물/Enemy/전투/조준/플레이어 체감은 별도 검증 대상입니다.

일정 테스트 재실행(프로젝트의 기존 LocalRubberbandMatrixPlan.h 필요):
```
g++ -std=c++17 -O2 Tools/Ravs/test_final_plan.cpp -o test_final_plan
./test_final_plan
```

### 최종 실측 요약 (완료 보고서)

본 프로젝트는 Unreal Engine 5.8 GE_AIReplication의 Mover 기반 멀티플레이 환경에서 네트워크 롤백이 플레이어의 화면에 전달되는 시각적 충격을 줄이는 연구다. RAVS(Rollback-Aware Adaptive Visual Smoothing)는 서버 권위, 물리 위치 및 기존 네트워크 예측을 유지하면서 로컬 캐릭터와 카메라의 수평 표시 위치를 후처리한다.

| 최종 실측 핵심 지표 | 결과 |
| --- | --- |
| 90회 종합 실험 | 90/90 완료 · 30개 조합 · 80,984개 샘플 |
| TX 1,200ms 최대 이동량 | R0 191.67 → R14 15.64cm (91.84% 감소) |
| 심각한 손실 3조건 평균 | 최대 이동량 88.17% · 가속도 45.99% · Jerk 53.99% 감소 |
| 실험 시간 | 857.61초 (14분 18초) · 준비 포함 |
| 평지 최종 후보 | R14 주력 / R13 빠른 복구 대안 |

R14는 심각한 손실 환경에서 유망하지만 모든 조건의 최적해는 아니다. TX 500ms·90°에서 최대 이동량 개선은 없었으며 TX 250ms와 TX 1,000ms의 일부 미분 지표는 악화됐다. 충돌·조준·체감 및 CPU 비용은 미검증이다. 현재 단계는 평지 알고리즘 개발 완료 및 실제 게임 환경 검증 준비다.

### 3. 최종 종합 실험 설계 및 결과 (완료 보고서)

실행 명령 Ravs.RunFinalConfirm · 프로필 13. Dedicated Server + 클라이언트 1명, Single Process PIE, Fixed 60Hz, 최대 FPS 120, Visual Camera, Mover smoothing ON 설정. 7.5초 시행 + 약 2초 준비. 손실 시작 2.5초, 방향 전환 2.55초, 입력 종료 5.5초. TX/RX는 송신/수신, BOTH는 양방향 손실 주입이다.

5개 알고리즘 × 6개 조건 × 3회 = 90회. 조건과 모드 순서를 순환하며 완전 무작위 배치는 아니다. 최대 카메라 이동량은 엔진 trial_metrics.csv의 시행별 peak 중앙값; 수평 인접 샘플 거리이며 FPS의 영향을 받는다.

| 조건 | R0 | R10 | R12 | R13 | R14 | R14 감소 |
| --- | --- | --- | --- | --- | --- | --- |
| 정상 · 180° | 4.17 | 4.17 | 4.17 | 4.17 | 4.19 | -0.49% |
| TX 250ms · 180° | 12.50 | 6.79 | 8.46 | 7.39 | 8.99 | 28.05% |
| TX 500ms · 90° | 9.32 | 9.32 | 9.32 | 9.32 | 9.32 | 0.00% |
| BOTH 500ms · 180° | 79.16 | 12.91 | 12.11 | 12.22 | 12.15 | 84.66% |
| TX 1,000ms · 180° | 116.67 | 29.23 | 15.19 | 13.87 | 13.98 | 88.02% |
| TX 1,200ms · 180° | 191.67 | 95.44 | 38.07 | 23.66 | 15.64 | 91.84% |

> 단위 cm/샘플, 감소율은 R0 대비. 음수는 증가. 원본 Trial_Final.zip / matrix_summary.csv 및 [8].


### 1,200ms에서 단계별 성능

| R0 | R10 | R12 | R13 | R14 |
| --- | --- | --- | --- | --- |
| 191.67cm | 95.44cm | 38.07cm | 23.66cm | 15.64cm |
| 기준 | −50.21% | −80.14% | −87.65% | −91.84% |

관측 범위: R0 187.50~191.67cm, R13 23.62~24.20cm, R14 14.99~16.10cm. R14의 가장 큰 관측값도 R13의 가장 작은 관측값보다 작았다. 이는 3회씩의 기술통계이며 최악 상황에 대한 보장은 아니다.

심각한 손실 세 조건(BOTH500, TX1000, TX1200)의 R0 대비 최대 이동량 감소율 단순 평균은 88.17%다. 네트워크 오류 빈도 감소율이나 사용자 체감 점수로 해석해서는 안 된다.

### 4. 움직임 품질 및 안전성 (완료 보고서)

P99는 2.4~5.5초 구간에서 실제 기록 시간 간격을 사용해 수평 위치를 수치 미분한 속도·가속도·Jerk 크기의 99백분위수다. 시행별 P99를 구한 뒤 조건별 중앙값을 사용했다. 양수는 감소, 음수는 증가다.

| R0 대비 R14 | 최대 이동 | P99 속도 | P99 가속도 | P99 Jerk |
| --- | --- | --- | --- | --- |
| 정상 · 180° | -0.5% | -0.7% | +2.1% | +0.5% |
| TX 250ms · 180° | +28.0% | -28.8% | -18.6% | -13.8% |
| TX 500ms · 90° | +0.0% | +0.5% | +12.4% | +7.8% |
| BOTH 500ms · 180° | +84.7% | +25.5% | +39.7% | +46.1% |
| TX 1,000ms · 180° | +88.0% | +11.0% | +38.6% | +47.0% |
| TX 1,200ms · 180° | +91.8% | -0.3% | +59.7% | +68.9% |


### 최종 후보 간 교환관계 (TX 1,200ms)

| 항목 | R13 | R14 | 감소율 |
| --- | --- | --- | --- |
| 최대 이동량 (cm) | 23.66 | 15.64 | +33.9% |
| P99 속도 (cm/s) | 1,997.13 | 1,660.18 | +16.9% |
| P99 가속도 (cm/s²) | 154,442.43 | 130,241.51 | +15.7% |
| P99 Jerk (백만 cm/s³) | 31.97 | 25.75 | +19.5% |
| 오프셋 활성 시간 (ms) | 400.06 | 499.87 | -24.9% |
| 시간 가중 평균 오프셋 (cm) | 5.12 | 7.17 | -39.9% |

R14는 TX1200에서 R13 대비 속도 16.9% 감소, 최대 이동량 33.9% 감소. 그러나 TX1000의 Jerk는 45.2% 증가했다. R14는 오프셋 활성 시간과 평균 오프셋도 늘어난다. R13은 빠른 복구 대안으로 유지한다.

전체 시행에서 캐릭터 추가 오프셋 ≤180cm, 카메라 R12 ≤150cm / R13·R14 ≤180cm 및 최종 잔여 오프셋 0cm를 확인했다. R14 속도 제한 35개 샘플, 카메라 충돌 차단 0개 샘플. R0/R14 롤백 총 480/477회로 발생 자체 감소가 목표는 아니다.

> 오프셋 활성 시간은 0.25cm 초과 샘플의 간격 합이며 전체 시행 평균은 시간 가중 평균이다. 플래그 횟수는 독립 사건 횟수가 아니다. [8].

### 5. 연구 한계 및 산출물 (완료 보고서)

### 검증된 범위와 남은 위험

평지에서 정상 통신 추가 보정 0회, 90° 최대 이동량 유지, 심각한 손실 완화 및 안전 상한 준수는 확인했다. R14 정상 통신 58번 시행에서 12.62cm 이동과 27.98ms 간격을 관측했으나 보정은 없었다. 16.7ms 초과 간격이 있는 시행은 10회(그중 R14 6회)이며 CPU 비용에 의한 것인지는 알 수 없다. 해당 이상값을 제외하지 않았다.

조건당 3회로 통계적 유의성, 임의 네트워크 조건 또는 최악 상황에 대한 일반화는 어렵다. 미분 지표는 샘플 dt 및 좌표 정밀도에 민감하며 CalcCamera 내부 dt와 기록 dt가 다를 수 있다. 오프라인 재생은 충돌·애니메이션·실제 엔진 순서까지 재현하지 않는다. 현재 맵은 평지이며 벽·Enemy·전투·조준·수직 이동·CPU·사용자 평가는 남았다.


### 재현 및 보존 자료

| 자료 ID | 프로젝트 내 파일 / 용도 |
| --- | --- |
| [1] | RAVS_v1_guide.md / v1 기본 구조 및 모드 |
| [2] | RAVS_v2_guide.md / Fast·Detail 및 R10 |
| [3] | RAVS_v2_1_guide.md / R11 Micro |
| [4] | RAVS_v2_2_guide.md / R12 독립 카메라 |
| [5] | RAVS_v2_3_guide.md / R13 Nano |
| [6] | RAVS_v2_4_guide.md / R14 Motion-Aware |
| [7] | RAVS_v2_4_2_final_confirm.zip 및 guide.md / 최종 일정·분석 |
| [8] | Trial_Final.zip / 원본; RAVS_final_confirm_analysis.zip / 분석 CSV·methodology.md |

재현: v2.4.2까지 순차 적용한 프로젝트를 백업하고 Development Editor x64 빌드 후 Output Log에서 Ravs.RunFinalConfirm 실행. Saved/Experiments/LocalRubberbandRavsFinal/<GUID>/ 전체 보존. Python numpy/pandas 설치 환경에서 Tools/Ravs/analyze_final.py "<GUID 폴더>" --out analysis_final 실행.

> 본 문서 작성에서는 원본 상태·설정·행 수·집계 및 기존 상세 분석 CSV를 대조했다. 전체 UE 빌드 재실행, 외부 문헌 검증 및 신규 실험은 수행하지 않았다. 후속 계획은 별도 문서 참조.

### 최종 분석 방법 원문 (methodology.md)

출처: `RAVS_final_analysis/methodology.md`

## Final confirm analysis
Source: Trial_Final.zip (engine status complete, 90 trials, 30 combinations, 3 each).
Engine trial_metrics.csv peak values are authoritative for peak_cm; independent recomputation from rounded CSV positions differs by at most 0.000951 cm.
Coordinates: horizontal camera x/y. Derivatives within each trial: velocity = successive displacement / recorded wall-clock time difference; acceleration = successive velocity difference / mean adjacent intervals; jerk = successive acceleration difference / (dt0+2*dt1+dt2)/4. P99 uses norm and end sample time in [2.4,5.5] seconds; no resampling, smoothing or outlier exclusion. Earlier analyses may use different numerical derivative conventions.
Offset mean is trapezoidal time-weighted norm over entire trial; active time sums intervals with end sample camera offset >0.25 cm. Camera and character max/final offsets are whole-trial norms. Safety counters sum per-sample flags, not necessarily distinct incidents. Reported rollbacks from trial_metrics.csv. Reduction % = 100*(1-candidate/reference); blank for zero reference. Median is across three trial-level metrics. No inferential statistical claims.
All 90 trials included. Trial 58 normal R14 peak 12.616116 cm; immediately preceding interval 27.975 ms, no rollback/character/camera correction. 10 trials contain a sample interval >16.7ms; association is not proof of cause. Camera internal DeltaTime not logged, so wall-clock speed is not an exact verification of internal budget. No obstacle/Enemy/aiming or subjective validation.


---

## 2026-12-07 — TX 자동 병렬 실측 결과

원본 결과 아카이브는 프로젝트의 `Validation/Runs/`에 보존. 다음은 원본 `tx_test_summary.csv` 기준이며, 실패한 초기 실행은 이동 성능 비교에서 제외한다.

| 실행 ID | 측정 | 정상 대조군 통과 | 손실 통과 | CHECK/INCOMPLETE |
|---|---:|---:|---:|---:|
| 20261207_021103_04cd3e74 | 0/54 | 0 | 0 | 54 INCOMPLETE |
| 20261207_104328_abe97edf | 0/54 | 0 | 0 | 54 INCOMPLETE |
| 20261207_130935_d5507368 (Display Isolation) | 54/54 | 18 | 4 | 32 CHECK |
| 20261207_133352_48ba9919 (Stabilization) | 54/54 | 18 | 25 | 11 CHECK |

초기 두 실행은 `ServerPort property unavailable`로 실제 PIE 시작 실패. 후속 포트 수정 후 54회 측정 성공. 초기 임시 삭제 WinError 5는 별도 실행기 수정 대상이었다.

| 패턴 | 이전 TX250 | 이전 TX1200 | 현재 TX250 | 현재 TX1200 |
|---|---:|---:|---:|---:|
| STRAIGHT | 0/3 | 0/3 | 3/3 | 1/3 |
| START | 3/3 | 1/3 | 3/3 | 2/3 |
| STOP | 0/3 | 0/3 | 3/3 | 2/3 |
| TURN90 | 0/3 | 0/3 | 3/3 | 0/3 |
| REVERSE | 0/3 | 0/3 | 3/3 | 0/3 |
| WALL | 0/3 | 0/3 | 3/3 | 2/3 |

| 지표 | 이전 | 현재 |
|---|---:|---:|
| 250ms 손실 입력 복구 이후 관측 | 224/277 (80.87%) | 274/274 (100.00%) |
| 1200ms 손실 입력 복구 이후 관측 | 222/1302 (17.05%) | 329/1304 (25.23%) |
| 최대 Display-Native 거리(cm) | 819.031 | 775.238 |
| 최대 복구 시간(s) | 2.042 | 2.107 |
| 최종 Display-Root 최대 오차(cm) | 0.000 | 0.000 |
| 최대 샘플 벽 관통(cm) | 0.000 | 0.000 |
| 회차별 중앙 FPS 평균 | 118.772 | 119.373 |

손실 조건 통과율 11.1%→69.4%, 250ms 18/18, 1200ms 7/18. 장기 방향 전환은 0/3씩. 정상 직선 대표 회차의 ACK backlog 중앙값 13→19, Root-Server 거리 중앙값 96→144cm(이전 원시 로그와 현재 진단 열 비교). 입력 이력 확대의 비용을 재검토해야 한다. 샘플 벽 관통 0은 프레임 사이 관통이 없음을 입증하지 않으며 독립 경로 서버 승인도 아니다.

오프라인 감지 replay(`Validation/previous_trace_detection_replay.csv`)는 이전 로그 기반으로 실제 새 네트워크 동작을 검증하지 않는다. Camera Follow Hotfix 및 통합 정리 후에는 새 UE 실측을 하지 않았다. 카메라 시각 확인은 별도로 필요하다.


---

## AMR v0.1 — 엔진 독립 검증 (2026-12-07)

`Tools/Tests/Movement/test_tx_amr_core.cpp` C++17 GCC `-Wall -Wextra -Werror`, AddressSanitizer/UBSan 통과. 합성 54슬롯에서 동일 직진 hold 차분 0cm, 미실행 슬롯 직진 +540cm, 90도 (-420.68,+420.68)cm, 반전 -738.4cm, 정지 -457.04cm. 입력 범위, 슬롯 수, 부분 복구, 역순 거절 테스트 포함. 이는 UE 실측이 아니다. UHT/UBT/PIE와 서버 실제 이동 반영은 미검증이며 이전 Stabilization 54회 수치를 AMR 결과로 사용하지 않는다. 상세 [07](07_AMR_PlayDemo.md).

### AMR v0.2 사전 검사 (합성 테스트, PIE 결과 아님)
GCC C++17 `-Wall -Wextra -Werror`, ASan/UBSan 통과. 20개 단일 debt/현재 방향 합성 사례에서 600cm/s, 2048cm/s² 제한, signed debt 정산 및 0.35cm 허용 오차 내 종료 확인(최장 167 frame). 클라이언트 감속/가속 및 기존 차분 검증 테스트 통과. UE 실행 및 실제 성능 수치 없음.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

### 현재 검증 범위
- 기존 v0.2 C++17 코어 20 합성 사례 및 입력/시간/속력 제한 회귀 통과. 최대 167 frame은 합성 결과, UE 실측 아님.
- 신규 관측/108 case worker 분할 C++ 테스트 통과. Python 분석기 및 worker routing 3개 unittest 통과(108 합성 측정, 54 pair 및 누락 사례 검출). 실제 AMR 108회 결과는 아직 없다.
- 과거 `Validation/Runs/`, `Validation/previous_trace_detection_replay.csv`, `Tests/`는 현재 업로드 ZIP에 없다. 이전 결과/수치는 역사적 요약으로만 보존, 원본 보관 여부는 확인할 수 없음. 별도 백업이 있다면 복원 권장. 가상의 원본을 생성하지 않는다.

---

## 2026-12-07 — Checkpoint v1 계측 후보 (실측 전)

Native/AMR 252회 계획 및 OBS 84회 녹화 계획 추가. 엔진 독립 테스트, 합성 CSV 및 영상 합성 검증만 수행. UE/OBS 실기 결과는 아직 없으며 기존 54/108회 결과를 신규 Native 비교로 재해석하지 않는다. [08 명세](08_AMR_Checkpoint_OBS.md).
