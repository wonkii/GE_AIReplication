# RAVS 실행 및 실험 가이드

> 현재 기준: AMR v0.2.1 (2026-12-07). [05: 시각 완화 기준선](05_TX_Recovery.md), [07: AMR 현행 사양](07_AMR_PlayDemo.md). 아래 이전 버전의 명령과 수치는 역사적 기록이며 최신 추가 절을 우선한다.


기준일: 2026-12-06 · 기준 구현: v2.4.2 · 다음 개발: v3.0 (계획)

**관리 규칙 (누적형)**: 기존 버전 내용은 삭제하거나 최신 내용으로 덮어쓰지 않는다. 새 버전이 나오면 파일 끝에 `## vX.Y.Z — 제목`을 추가하고, 그 아래 `### 변경 사항 / 검증 / 결정` 등 필요한 항목을 작성한다. 오기 수정은 해당 버전 아래 정정 근거를 남기거나 최신 버전의 정정 항목에 기록한다. 구현, 실측, 오프라인, 제안 및 미검증을 명시한다. 원본 문서에 적힌 과거 시점의 미검증/예상/권장 문구는 당시 상태를 나타내며 최신 상태와 혼동하지 않는다. 원본의 프로젝트 상대 경로는 프로젝트 루트 기준이며, 이 통합 파일의 위치에서 링크가 직접 연결되지 않을 수 있다.

설치, 실행 명령, 실험 조건, 로그 경로, 분석 및 재현 명령. 과거 버전 명령은 역사적 기록이며 최신 실행은 마지막 해당 버전 섹션을 우선한다.

관련 문서: [00 RAVS 이전 연구 및 기준선 기록](00_Pre_RAVS_Research.md) · [01 RAVS 개발 및 알고리즘 변경 이력](01_Development_History.md) · [03 RAVS 실험 결과 및 검증 이력](03_Experiment_Results.md) · [04 RAVS 연구 계획 및 후속 개발 이력](04_Research_Roadmap.md)


---

## v1.0 — R0–R6 캐릭터 보정

> 출처: `RAVS_v1_guide.md`.

### 실제 PIE 실험

1. 원본 프로젝트 백업 후 ZIP 내 Source/Tools/docs를 프로젝트 루트에 덮어쓰기. UE 5.8 Editor target C++ 빌드 (Live Coding보다 Editor 종료 후 전체 빌드 권장). UHT/UBT 오류가 있으면 먼저 수정. 기존 content/config 그대로 사용.
2. `Lv_LocalRubberbandCompare` 맵. PIE Play As Client, dedicated server, Run Under One Process. 실험 클라이언트 창 focus. Config/DefaultNetworkPrediction.ini: fixed 60Hz, smoothing true, np.DisableSmoothing=0. 기존 실험처럼 frame rate 일정하게 유지 (예: t.MaxFPS 120), 다른 앱 부하/로그 과부하 최소화.
3. 먼저 G 키로 기존 18회 visual-camera 진단을 실행하여 이전 R0와 유사한 root/visual/camera 및 rollback count를 확인. H/J 등의 기존 실험은 유지. 시작/종료 중 수동 이동/카메라 입력 금지. 이전과 다르면 L 실행 전 계층, 카메라 및 montage/animation parity 점검.
4. L 키: 전체 560회(7모드 × 16조건 × 5반복), 각 7.5초 + 새 pawn 준비. L 다시 누르면 중지. 전체 시행의 순수 시험 시간 70분, 준비/저장 추가. 모드 순서를 각 조건 반복에 따라 순환. 16조건은 기존 matrix: 정상 0/45/90/135/180°, TX500ms 동일 5각, TX100/250/1000/1200ms 180°, RX500ms 180°, BOTH500ms 180°. 이벤트 타이밍 및 기존 abort 조건 유지. 장시간 로그가 커질 수 있으므로 저장 공간 확보. `Saved/Experiments/LocalRubberbandRavs/<GUID>/` 결과 저장.
5. 로그 처리:
```
python Tools/Ravs/analyze_live.py Saved/Experiments/LocalRubberbandRavs/<GUID>
```
`analysis/live_trials.csv`, `live_medians.csv`, `live_paired.csv`, `coverage.csv` 확인. 실제 카메라 좌표 사용. 완료된 trial만 포함. 조건별 5회 coverage, 샘플 dt, timing, role 및 settings 검증. 기존 diagnostic_phases의 visual 열은 native anchor; samples의 visual 열은 actual mesh, native 열은 native anchor. `ravs_*`는 프레임 후처리 관측값이다. event metadata에 실제 파라미터 저장. 분석 스크립트는 기존 로그에 새 컬럼을 모사한 smoke test만 통과했다.
6. R6 후보는 실제 시험에서 R0 대비 peak camera/visual 50% 및 p99 accel 40% 감소를 지향하되, 정상 환경 추가 보정 0, rollback 및 root 통계 불변(확률적 변동 고려), final offset < .5cm, added offset <= cap, collision/실제 gap, 일정한 fps, 입력 지연 및 역방향 거리 확인. 단순히 peak만 낮아도 gap/반응성이 악화되면 탈락. 완전한 입력-화면 latency, 같은 sim frame root/server 비교 및 주관적 체감은 별도의 시험 필요.
7. 벽·enemy·점프·이동 플랫폼·teleport·카메라 회전 시험은 이후 추가. 현재 L matrix는 기존 평면 이동/손실 실험이며 이런 상황 자동 시험을 포함하지 않는다. XY-only 정책으로 수직/회전 correction 제외. 장시간 세션이 중단되면 완전한 새 run 권장 (resume 미구현).

### 세부 조정 CVar (시험 시작 전 설정, 매 pawn Configure에서 snapshot)

```
ravs.Threshold 12
ravs.MaxOffset 180
ravs.MaxGap 220
ravs.TimeScale 1
ravs.Deadline 0.65
ravs.Accel 12000
```
R6은 TimeScale ×1.25, Accel ×2. 기본값을 바꾸면 R5/R6 모두 영향 받으므로 첫 전체 run은 기본값 사용. 81개 탐색은 offline에서만 진행됨. 실제 PIE 확인 후 threshold, cap, timeScale, acceleration을 순차적으로 조정하고 반복 검증할 것.


---

## v1.1 — 자동 PIE Full Suite

> 출처: `RAVS_v1_1_auto_suite.zip / docs/Ravs/AutoSuite.md`.

### 설치와 실행

이 패치는 이미 빌드에 성공한 RAVS v1 프로젝트에 적용하는 증분 패치입니다. 기존 파일을 백업하고 ZIP의 Source 폴더를 프로젝트 루트에 덮어씁니다. UE Editor를 종료한 상태에서 Development_Editor x64 전체 빌드 후 Editor를 실행합니다. 현재 PIE가 없는 상태에서 Output Log의 명령 입력줄에 `Ravs.RunSuite` 를 입력합니다. 다른 맵에 저장되지 않은 변경이 있으면 UE의 저장 확인에 응답해야 합니다. 일반 PIE에는 자동 시작하지 않으며 기존 G/L 수동 모드는 유지됩니다.

명령은 `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandCompare`를 열고 임시 PIE 설정(클라이언트 1, 전용 서버, 단일 프로세스, 외부 PIE 네트워크 에뮬레이션 OFF)을 생성합니다. NP 설정은 Fixed 60Hz, smoothing ON, input send count 6, fault limit 6으로 메모리에서 지정하고, 실제 client/server world 설정을 검증합니다. `t.MaxFPS=120`은 상한이지 실제 FPS 보장이 아닙니다. 기존 로그의 `np.DisableSmoothing`은 미등록(-1)이므로 선택 항목으로 취급합니다. 등록된 경우에만 0으로 지정합니다. RAVS CVar는 threshold 12, max offset 180, max gap 220, time scale 1, deadline .65, accel 12000. R6 기존 배율은 그대로 유지합니다. 영구 config를 수정하지 않고, 정상 PIE 종료 시 기존 NP/CVar 값을 복구하도록 설계했습니다.

### 자동 순서

1. 실제 월드 구성, 로컬 autonomous pawn 및 서버 counterpart, 입력 매핑 확인(최대 45초, 2초 안정화). PIE client가 시작되지 않으면 90초 watchdog.
2. 기존 G 실험 18회: 6조건 × 3반복, R0 + Visual Camera. 기존 자동 pawn 생성·이동·fault schedule·로그 검증을 재사용합니다.
3. Baseline gate: 각 시행의 2.4~5.5초 카메라 수평 변위, 30개 이상 유효 샘플, 유효율 >=90%, 평균 dt 5~16.7ms. 6조건 각각 3개, 최대 변위 중앙값이 이전 동일 설정 중앙값의 0.25~4배 이내, 정상 조건 3회 모두 rollback=0, fault 조건은 median rollback>0. 엄격한 재현성/동등성 검정이 아니라 실패한 실험을 걸러내기 위한 임시 screening 기준입니다. 실패 시 560회는 시작하지 않습니다.
4. 기존 L 실험 560회(7모드 × 16조건 × 5반복). 동일 trial quality 검사, 기존 schedule/CSV/network 오류 검사 유지. 기존 모드 및 알고리즘은 수정하지 않습니다.
5. 112개 모드/조건 그룹에 대해 5개씩 완료 확인, R0 대비 최대 camera XY 변위 중앙값 감소율 요약 생성, 자동 PIE 종료 요청. 실패/사용자 중단에도 로그 유지, status 기록. Stop PIE로 언제든 중단 가능합니다. 중단 후 자동 재개 없음.

총 578회, 실제 시행 시간만 72분 15초, 각 시행 준비 최소 2초 포함 시 약 91분 31초 이상(로딩·저장 추가). 충분한 디스크 공간 확보, 렌더링 창을 최소화하거나 다른 작업으로 부하를 주지 말 것. 실험 중 키보드·마우스 조작 금지.

### 결과

`Saved/Experiments/LocalRubberbandRavsSuite/<GUID>/` 전체를 압축해 전달합니다.
- `status.txt`: running/complete/stopped 및 종료 사유
- `settings.txt`: 요청 설정 및 선택 CVar 존재 여부 (실제 NP 설정은 각 trial의 diag_settings에 기록)
- `trial_metrics.csv`: 시행별 camera peak, sampling interval, valid samples, rollback
- `baseline_gate.csv`: 조건별 기준 검사 결과
- `matrix_summary.csv`: 112개 그룹의 camera peak median 및 R0 대비 감소율(전체 완료 시)
- `Baseline/`, `RAVS/`: 기존 auto_events.csv, samples.csv, mover_rollbacks.csv, simulation_ticks.csv, diagnostic_phases.csv

상세 분석(기존 RAVS v1의 Tools/Ravs/analyze_live.py, numpy/pandas 필요):
```
python Tools/Ravs/analyze_live.py Saved/Experiments/LocalRubberbandRavsSuite/<GUID>/RAVS
```
자동 요약은 최대 camera 변위 기준입니다. 상세 속도/가속도/jerk/offset 및 paired 분석은 위 스크립트 또는 로그 전달로 진행합니다. 자동 파라미터 변경은 하지 않습니다.


---

## v1.2 — 수동 Interactive Demo

> 출처: `RAVS_v1_2_guide.md`.

### 적용

RAVS v1 + v1.1 Auto Suite가 이미 적용된 GE_AIReplication (UE 5.8) 프로젝트용 덮어쓰기 패치입니다. 원본 프로젝트 및 기존 v1.1 파일을 백업하고, 에디터를 종료한 상태에서 ZIP의 `Source` 폴더를 프로젝트 루트에 덮어쓴 뒤 Development Editor / Win64 빌드를 진행합니다. 변경 파일은 `LocalRubberbandComparisonSubsystem.h/.cpp` 두 개뿐입니다. Pawn, RAVS Core, RAVS Component 및 기존 실험 계획 파일은 변경하지 않습니다.

### 실행

PIE를 시작하지 않은 상태에서 Unreal Editor의 Output Log 명령 입력란에 `Ravs.PlayDemo`를 입력합니다. 맵 저장 확인이 나오면 저장 여부를 확인하세요. 기존 v1.1과 동일한 PIE 및 Network Prediction 설정(Fixed 60Hz, smoothing ON, send count 6, fault limit 6, single client + dedicated server in one process, FPS cap 120, RAVS CVars 기본값)을 사용하며, 에디터 네트워크 에뮬레이션은 끕니다. 기본 R6, Visual Camera, 수동 TX 500ms, 자동 손실 OFF, 디버그 마커 OFF입니다. CMC 기본 Pawn의 입력 매핑을 확보한 뒤 서버에서 Mover Pawn으로 전환하고 클라이언트 입력 준비 후 R6을 활성화합니다. HUD가 `RAVS R6`를 표시하면 게임 화면을 클릭하고 이동하세요. 자동 실험을 실행하지 않습니다. 시작이 실패하면 Output Log의 `[RAVS Demo]` 및 `[RAVS Suite]` 메시지를 확인하세요. 공유 startup watchdog은 90초, Pawn 교체 대기는 최대 10초입니다. PIE 종료 시 기존 v1.1 설정 복원 로직을 사용합니다.

| 조작 | 기능 |
|---|---|
| WASD / Mouse / Space | 기존 이동 / 시점 / 점프 입력 |
| 3 | R0 (Mover + Visual Camera) |
| 4 | R3 (연속 롤백) |
| 5 | R6 (최적화 후보) |
| [ / ] | 이전 / 다음 R0~R6 (순환) |
| T | 즉시 선택된 손실 주입, 진행 중 다시 누르면 취소 |
| R | 이동 중 자동 손실 ON/OFF (복원 이후 5초 간격, WASD 입력 필요) |
| Y | TX → RX → BOTH 순환 |
| U / I | 100, 250, 500, 1000, 1200, 1500ms 중 감소 / 증가 |
| V | Root(빨강), Native Anchor(파랑), Mitigation Anchor(초록) 마커 |
| 1 / 2 | 기존 CMC 비교 모드 (새 Pawn으로 교체) |
| G / L | 기존 수동 자동 실험 시작/취소 (시작 전 WASD 해제) |
| Stop PIE | 종료 |

R0~R6 간 전환은 기존 Mover Pawn을 유지합니다. 손실 진행 중, 손실 복원 후 750ms 이내 또는 추가 오프셋이 0.5cm 이상일 때는 RAVS 모드 변경을 막습니다. 손실 종류/길이 변경은 손실 중 적용되지 않습니다. 자동 손실은 수동 T와 동일한 선택값을 사용합니다. 실제 주입은 기존 client NetDriver의 packet simulation setting을 사용하며 전송(TX)/수신(RX) 각 방향에 100% 손실을 지정합니다. 원래 설정은 손실 종료/취소, Pawn 교체, PIE 종료 시 복원합니다. 정확한 손실 타이밍은 월드 Tick 및 프레임 상황에 따라 달라집니다.

일반 PIE에서도 비교 맵의 one-process Play As Client 및 Fixed Tick + smoothing ON 환경에서 3/4/5를 사용할 수 있습니다. `Ravs.PlayDemo`가 가장 일관된 실행 방법입니다. G/L 등 기존 실험이 시작되면 수동 RAVS 모드를 종료합니다. 실험 후 3/4/5로 수동 모드를 다시 선택할 수 있습니다. 기존 `Ravs.RunSuite`는 여전히 18+560회 자동 실험용입니다. 두 명령은 PIE가 종료된 상태에서 별도로 실행해야 합니다.

### HUD 및 로그

HUD: 실제 RAVS 모드, Visual Camera, 월드 delta 기반 FPS 추정, 선택 손실 및 현재 client NetDriver TX/RX, 남은 시간, 롤백 콜백 수, 수용한 보정 이벤트 수, 잔여 추정 벡터의 크기, 추가 오프셋 및 상한, 수평 visual-root gap, limit/deadline/blocked 현재 상태, 목표 수렴 시간. 롤백/이벤트/손실 카운트는 모드 변경 시 초기화됩니다. 순간 플래그는 한 프레임 표시일 수 있으므로 상세 판단은 CSV로 하세요. HUD의 `residual`은 Mover 움직임으로부터 추정한 보정량이며 서버의 정확한 예측 오차가 아닙니다. 월드 delta 기반 FPS 역시 렌더링 FPS의 정밀 측정값이 아닙니다.

`Saved/Experiments/LocalRubberbandRavsDemo/<GUID>/`

- `samples.csv`: 기존 위치/속도/카메라/롤백/RAVS 상태 스키마 유지. 같은 수동 세션에서 모드 전환 시 segment가 증가합니다.
- `mover_rollbacks.csv`: 기존 롤백 콜백 로그.
- `manual_controls.csv`: 상태 변경을 관찰한 샘플 시점, segment, RAVS 모드, auto loss, 선택 지속시간/방향, burst 상태/횟수, 실제 TX/RX 및 실효 설정. `samples.csv`의 time_s와 같은 시간 기준. 정확한 네트워크 패킷 타임스탬프가 아니라 프레임 단위 관찰 기록입니다.

수동 모드에서 CMC 또는 자동 실험으로 넘어가면 수동 로그를 닫습니다. 새 수동 모드 시작 시 새 GUID가 생성됩니다. 정상적인 PIE 종료 시 버퍼를 flush합니다. 장시간 로그를 쌓을 경우 저장 용량에 주의하세요. CSV 저장 오류는 HUD에 표시됩니다.

### 권장 체감 비교

1. 3(R0), Y로 TX 선택, U/I로 1200ms 설정, R 자동 손실 OFF 확인.
2. W로 직진하다 T를 누르고 바로 S로 반전. 손실 및 보정이 끝날 때까지 기다림.
3. 5(R6), 같은 위치/방향/손실로 반복. 마우스를 고정하고 같은 타이밍에 전환하면 비교에 유리합니다.
4. BOTH 500ms 및 TX 500ms 90도 전환도 각각 R0/R3/R6으로 비교. V를 켜면 실제 위치와 화면 위치가 어긋나는 정도를 확인할 수 있습니다.
5. 체감이 좋지 않은 상황은 모드, TX/RX/BOTH, 시간, 이동 방향, 벽/점프 여부를 기록하고 로그와 함께 전달하세요.


---

## v1.2.1 — 빌드 핫픽스

> 출처: `RAVS_v1_2_1_build_hotfix.zip 및 이전 빌드 오류 기록`.

### 적용

v1.2 적용 상태에서 Editor를 종료하고 핫픽스 ZIP의 `Source`를 덮어쓴 뒤 Development Editor x64 빌드.


---

## v2.0 — R7–R10 및 Fast/Detail

> 출처: `RAVS_v2_guide.md`.

### 적용

v1.2.1 핫픽스가 적용된 UE 5.8 GE_AIReplication 프로젝트를 백업하고 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓴다. 에디터 종료 후 Development Editor x64 빌드. 엔진 소스 변경 없음. 기존 프로젝트의 LocalRubberbandMatrixPlan.h 등은 유지한다.

### 실행

PIE를 시작하지 않은 상태에서 Output Log에 한 명령만 입력한다.

- `Ravs.RunFast`: R0/R6/R10 × 6조건 × 3회 = 54회. 약 9~11분 예상.
- `Ravs.RunDetail`: R0/R6/R7/R8/R9/R10 × 6조건 × 5회 = 180회. 약 29~35분 예상.
- `Ravs.RunSuite`: 기존 18+560회 전체 실험 유지 (R0~R6).
- `Ravs.PlayDemo`: R10으로 시작. 3=R0, 4=R3, 5=R6, 6=R10, [/] R0~R10 순환. T/R/Y/U/I/V는 v1.2와 동일.

첫 검증은 RunFast만 실행한다. Fast/Detail은 기존 18회 기준 재현을 생략하나 동일 세션 내 R0를 측정한다. 정상 180도 조건의 롤백은 0회여야 한다. 모든 시행의 설정 확인, 신선한 Pawn, 이동 검사, 네트워크 손실 주입/복원, 콜백 수와 유효 샘플/시간 간격 검사는 유지한다. 기존 120 FPS 상한, 60Hz 시뮬레이션, 손실 시점 2.5초, 전환 2.55초, 입력 해제 5.5초, 종료 7.5초 및 준비 2초 유지. TimeDilation/배속 미사용. 실험 중 입력하지 않는다. Stop PIE로 중단 가능, 자동 재개는 없다.

6조건: N0_A180, TX0250_A180, TX0500_A090, BOTH0500_A180, TX1000_A180, TX1200_A180. 매 반복마다 조건 순서 및 모드 순환 순서를 바꾼다. 빠른 모드는 스크리닝일 뿐 통계적 우월성 검증이 아니다. 1500ms, RX, 직진/45/135도, 벽/점프/전투는 후속 검증에 포함할 필요가 있다. v2 상세는 6개 핵심 조건의 기능별 분석용이고 기존 전체 16조건과 동일하지 않다.

### 로그 및 분석

Fast/Detail: `Saved/Experiments/LocalRubberbandRavsV2/<GUID>/` 전체를 전달. status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/{auto_events.csv,samples.csv,mover_rollbacks.csv}. 내부 진단 및 매 시뮬레이션 틱 CSV는 생략하고 콜백 수는 유지한다. 실제 플레이 샘플은 기존 수준으로 수집. 정확한 내부 상태 원인 분석에는 기존 상세 진단 또는 추가 코드가 필요하다.

```
python Tools/Ravs/analyze_v2.py "Saved/Experiments/LocalRubberbandRavsV2/<GUID>/RAVS"
```

numpy/pandas 필요. 완료 시행만 분석, 모드/조건별 중앙값 및 R6 대비 변화율과 coverage를 생성. 실험 자체는 Python 없이 실행 및 저장 가능.


---

## v2.1 — R11 및 Micro

> 출처: `RAVS_v2_1_guide.md`.

### 적용

- v2 (`RAVS_v2_fast_suite.zip`) 적용 상태의 GE_AIReplication을 백업합니다.
- Editor 종료 후 이 패치의 Source, Tools, docs 폴더를 프로젝트 루트에 덮어씁니다. 5개 Source 파일을 교체합니다. UE 5.8 Development Editor x64 전체 빌드.
- PIE가 시작되지 않은 상태에서 Output Log 명령: `Ravs.RunMicro`.
- R10/R11 × N0_A180, TX0250_A180, TX0500_A090, TX1200_A180 × 3회 = 24회. 각 시행 7.5초, 준비 약 2초. 기존 실측 514.638초/54 × 24 = 228.73초(3분49초); 시작/종료 별도. 실제 신규 엔진 시간 미검증.
- 기존 RAVS suite 설정 자동 적용, 경량 로그, 교차 순서, 완료 후 PIE 종료/설정 복원 경로 재사용. 정상 통신의 롤백 검사 및 표본 검사 유지.
- 결과: Saved/Experiments/LocalRubberbandRavsV21/<GUID>/ (status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/auto_events.csv, samples.csv, mover_rollbacks.csv). GUID 폴더 전체를 압축. Micro matrix_summary는 R10 기준.
- `Ravs.RunConfirm`은 R0/R10/R11 × 기존 6조건 × 3 = 54회 (약 9분). Micro 성공 이후에만 실행. 기존 RunFast(54, R0/6/10), RunDetail(180, R0/6/7/8/9/10), RunSuite(578)는 유지. RunDetail은 R11 기능별 비교가 아님.
- `Ravs.PlayDemo` 시작 모드 R11. 6키 R10, 그 상태에서 ] 키 R11, [ 키 R10. 3키 R0, 5키 R6. T 손실, R 자동, Y 방향, U/I 기간, V 위치 마커. 기존 모드 전환 안전조건 유지.

### 재현

프로젝트 루트에서 C++17 컴파일러로 `g++ -std=c++17 -O2 Tools/Ravs/replay_v21.cpp -o replay_v21` 실행. 인자 없이 실행하면 합성 및 계획 테스트. `python Tools/Ravs/replay_v21_search.py Trials.zip ./replay_v21 Tools/Ravs/results_v21` (numpy, pandas). 기존 ZIP 내부 RAVS/samples.csv 구조 사용.
실제 새 결과: `python Tools/Ravs/analyze_v21.py "Saved/Experiments/LocalRubberbandRavsV21/<GUID>/RAVS"`.
- 2.4~5.5초 수평 이동, 실제 dt 이용; sampling/coverage, median, gap, acceleration, jerk, final offset 확인.
- Micro에는 R0가 없으며 R10 상대 비교. 90도에서 accepted 증가만으로 성공이라 판정하지 않음. peak/jerk/gap 악화, 250ms 과보정, 1200ms 최악 시행 확인. 목표: 정상 보정 0, 최대 추가 180 이하, 최종 0, 90도 peak 8cm 이하, 250ms extra 25cm 이하, 1200ms peak 90cm 이하(연구 목표이지 달성 보장 아님).


---

## v2.2 — R12 독립 카메라

> 출처: `RAVS_v2_2_guide.md`.

### 설치 및 실행

기존 v2.1이 적용된 GE_AIReplication 프로젝트를 백업하고 ZIP의 Source, Tools, docs를 루트에 덮어씁니다. UE Editor 종료 상태에서 Development Editor x64 전체 빌드. Editor를 열고 PIE 시작 전 Output Log에 `Ravs.RunCameraMicro` 입력. 기존 `Ravs.RunMicro`는 R10/R11 비교를 보존합니다.

- `Ravs.RunCameraMicro`: R10/R12, 정상 180°, TX 500ms 90°, BOTH 500ms 180°, TX 1200ms 180°, 조건별 3회, 24회. 예상 약 3분 49초 (기존 실측 시행 시간 기준), 시작/종료 별도. 설정 및 PIE 실행/종료 자동.
- `Ravs.RunCameraConfirm`: R0/R10/R12, 기존 집중 6조건, 3회, 54회. Micro 통과 후만 사용.
- `Ravs.PlayDemo`: R12 기본. 3=R0, 4=R3, 5=R6, 6=R10, 7=R12, [/] 순환 R0~R12. T 즉시 손실, R 자동 손실, Y TX/RX/BOTH, U/I 지속 시간, V 마커. 모드 전환은 캐릭터 및 카메라 오프셋 수렴 후 가능.
- 기존 RunSuite, RunFast, RunDetail, RunMicro, RunConfirm 유지.

### 로그 및 분석

결과 `Saved/Experiments/LocalRubberbandRavsV22/<GUID>/` 전체 ZIP 전달. status/settings/trial_metrics/matrix_summary 및 RAVS의 samples/auto_events/mover_rollbacks.

```
python Tools/Ravs/analyze_v22.py "Saved/Experiments/LocalRubberbandRavsV22/<GUID>"
```
NumPy, pandas 필요. analysis_v22에 시행별/조건별/비교/peak_frame_diagnostics.csv 생성. 기존 v2.1 로그로 호환 검증. 주요 신규 CSV 필드: safety_projection_x/y(캐릭터 R7~R10/R12 V2 최종 gap projection만, soft saturation 및 다른 snap은 제외), base_camera_x/y/z, camera_ravs_offset_x/y, accepted/limited/blocked, residual_x/y, camera_calc_frame/sample_engine_frame. 실제 카메라 위치는 PlayerCameraManager 기록, base+offset은 CalcCamera에서 계산한 값. 프레임 차이 및 불일치 검사를 확인. 샘플 시점이 달라질 수 있으므로 지표를 강제적인 물리 인과관계로 해석하지 않음. 최소 필요 캐릭터 이동량 계산은 기본 maxGap 220cm 가정. Jerk는 시간 간격 기반 수치 미분이며 보정만의 Jerk와 정상 이동 Jerk를 정확히 분리한 것은 아님.


---

## v2.3 — R13 Quintic 복구

> 출처: `RAVS_v2_3_guide.md`.

### 적용

- v2.2 적용 프로젝트를 백업하고 Editor를 종료합니다. ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어씁니다. 엔진 소스 수정 불필요.
- Development Editor x64 빌드 후 Editor Output Log (PIE 미실행 상태)에서 `Ravs.RunCameraNano` 실행.
- 12회: TX 1000/1200ms · 180°, R12/R13, 각 3회. 기존 7.5초 trial + 약 2.03초 준비 유지. 예상 약 114초 + PIE 시작/종료. 교차 배치.
- `Saved/Experiments/LocalRubberbandRavsV23/<GUID>/` 전체를 압축하여 분석에 사용. status.txt가 complete인지 확인.

### 명령어

| 명령어 | 구성 |
|---|---|
| Ravs.RunCameraNano | R12/R13 × TX1000/TX1200 × 3 = 12 |
| Ravs.RunRecoveryMicro | R12/R13 × 정상, TX500/90°, BOTH500/180°, TX1200/180° × 3 = 24 |
| Ravs.RunRecoveryConfirm | R0/R12/R13 × 기존 6조건 × 3 = 54 |
| Ravs.PlayDemo | 수동 R13 시작, 7 R12, 8 R13, [/] 순환 0~13, 기존 T/R/Y/U/I/V 유지 |
| Ravs.RunCameraMicro / Ravs.RunCameraConfirm | 기존 R10/R12 실험 유지 |
| Ravs.RunMicro / Ravs.RunConfirm / Ravs.RunFast / Ravs.RunDetail / Ravs.RunSuite | 기존 비교군 유지 |

### 로그

기존 모든 샘플 필드 유지, 추가: camera_recovery_rate_x/y, camera_recovery_accel_x/y, camera_recovery_age_s, camera_recovery_duration_s, camera_correction_eligible. R12는 복구 미분 상태가 없으므로 NA. R13 rate/accel은 계획 궤적 상태이며, 최종 카메라 실측 속도/가속도 아님. ravs_camera_settings 이벤트에 실제 카메라 설정 기록. 기존 camera_calc_frame/sample_engine_frame과 base_camera 및 camera_ravs_offset 유지.


---

## v2.4 — R14 Motion-Aware 복구

> 출처: `RAVS_v2_4_guide.md`.

### 설치 / 실행

- v2.3이 적용된 프로젝트를 백업하고 Editor를 닫은 뒤 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓴다.
- Development Editor x64 빌드. UE 5.8 전체 컴파일과 PIE는 이 패치 제작 환경에서 수행하지 못했다.
- PIE 미실행 상태의 Output Log에서 `Ravs.RunMotionNano` 실행. TX 1000/1200 ms, 180° turn, R13/R14 각각 3회 (12회, 기존 실측 기준 약 1분 54초 + PIE 준비/종료).
- 결과: `Saved/Experiments/LocalRubberbandRavsV24/<GUID>/` 전체 압축. status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/{auto_events,samples,mover_rollbacks}.csv 포함.
- Nano 통과 후에만 `Ravs.RunMotionMicro` (R13/R14, 정상 180°, TX500 90°, BOTH500 180°, TX1200 180°, 각 3회, 24회, 약 4분).
- 최종 R14 후보 확인: `Ravs.RunMotionConfirm` (R0/R10/R12/R14, 정상 180°, TX250 180°, TX500 90°, BOTH500 180°, TX1000 180°, TX1200 180°, 각 3회, 72회, 약 11분 26초 + 준비/종료). R14가 실패하면 R13 또는 R12를 보존하고 기존 `Ravs.RunRecoveryConfirm` 등을 사용한다. 이 프로필은 R14 전용이며 자동 채택을 하지 않는다.
- 기존 명령의 비교군/프로필은 변경하지 않았다. `Ravs.PlayDemo`는 R14로 시작; 7=R12, 8=R13, 9=R14, [ / ] = R0~R14 순환. 손실 조작 T/R/Y/U/I, V 마커 유지.


---

## v2.4 (Micro 회귀 검증) — 동일 코드의 후속 실행

> 출처: `RAVS_v241_analysis 및 기존 실험 기록`.

### 실행

기존 v2.4의 `Ravs.RunMotionMicro` 실행. 정상, TX500/90°, BOTH500/180°, TX1200/180° 각 3회 × R13/R14 = 24회.


---

## v2.4.2 — 최종 90회 종합 검증

> 출처: `RAVS_v2_4_2_guide.md`.

### 설치와 실행

기존 v2.4 패치가 적용된 프로젝트 전용 증분 패치입니다. 프로젝트 백업 후 Unreal Editor를 종료하고 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓰세요. Development Editor x64 빌드 후 PIE 미실행 상태에서 Output Log에 다음을 입력합니다.

```
Ravs.RunFinalConfirm
```

새 프로필 13은 R0/R10/R12/R13/R14 비교용입니다. 기존 `Ravs.RunMotionConfirm` (72회), `Ravs.RunMotionNano`, `Ravs.RunMotionMicro`, 기타 실험 및 수동 플레이 명령은 그대로 유지됩니다. 기존 자동 설정(PIE client 1 + dedicated server, single process, Fixed Tick 60Hz, Mover smoothing ON, Visual Camera, 최대 FPS 120, 자체 손실 주입)과 시행 시간(7.5초, 손실 2.5초부터, 방향전환 2.55초, 입력 종료 5.5초)을 재사용합니다. 게임 배속, 알고리즘 또는 맵 변경은 없습니다.

### 실험 매트릭스

|조건|R0|R10|R12|R13|R14|
|---|---:|---:|---:|---:|---:|
|정상 통신 180°|3|3|3|3|3|
|TX 250ms 180°|3|3|3|3|3|
|TX 500ms 90°|3|3|3|3|3|
|BOTH 500ms 180°|3|3|3|3|3|
|TX 1000ms 180°|3|3|3|3|3|
|TX 1200ms 180°|3|3|3|3|3|

5개 알고리즘 × 6개 조건 × 3회 = 90회. 기존 실측 시행당 약 9.53초 기준 14분 18초 + PIE 시작/종료 및 preflight 시간. 한 조건을 한 블록으로 5개 모드를 실행하고, 반복마다 조건 시작점과 모드 순서를 순환합니다. 각 조건에서 각 모드가 서로 다른 세 순서 위치를 차지합니다. 이는 고정 순서 편향을 줄이는 방식이지 무작위화나 완전한 순서 균형화는 아닙니다. 실제 일정은 Tools/Ravs/final_schedule.csv에 포함됩니다.

### 로그 및 완료 판정

`Saved/Experiments/LocalRubberbandRavsFinal/<GUID>/` 전체를 압축하여 전달하세요.
- status.txt: status=complete, reason=focused_trials_complete
- settings.txt: profile=13(키 이름 focused_profile), planned_trials=90 및 조건/모드/반복/설정 기록
- trial_metrics.csv: 90개 완료 시행
- matrix_summary.csv: 30개 조합의 3회 중앙값 및 R0 기준 최대 카메라 이동량 감소율
- RAVS/auto_events.csv, samples.csv, mover_rollbacks.csv: 기존 경량 로그. run_start detail은 RAVS_FINAL_90x7.5s

기존 런타임 검증(설정, 정상 통신 롤백 없음, 샘플링, 파일 기록, 각 조합 3회 완료)을 재사용합니다. 실패/취소 시 로그를 보존하지만 자동 이어하기는 없습니다. 실험 완료는 성능 우수 또는 제품 안전성 보장을 의미하지 않습니다.

### 분석

Python numpy/pandas가 설치된 환경에서 프로젝트 루트 기준:
```
python Tools/Ravs/analyze_final.py "<GUID 폴더>" --out analysis_final
```
기존 분석의 2.4~5.5초 수평 위치 기반 측정 정의를 유지합니다. 신규 프로필은 정확한 시행 순서, 조건 라벨, 완료 이벤트 수 및 status.txt까지 확인합니다. 불완전한 90회 실행은 부분 분석을 남기더라도 종료코드 오류로 표시합니다. R0 기준 `comparison_vs_R0.csv`, R14 대 R13 직접 비교 `R14_vs_R13.csv`, `dispersion.csv`, `coverage_status.txt`, `expected_schedule.csv` 및 기존 live_trials/live_medians/live_paired/coverage/peak_frame_diagnostics를 생성합니다. 비교율은 양수=감소이며 기준이 0이면 정의되지 않습니다. 반복 번호 비교는 순서상 대응이며 동일한 네트워크 트레이스를 뜻하지 않습니다.

---

## v2.4.2 이후 — 수동 데모 시각화 패치

### 설치 및 시작

1. 현재 프로젝트를 백업하고 Unreal Editor를 종료한다. 제공된 ZIP의 `Source/` 및 `docs/`를 프로젝트 루트에 덮어쓴다. 전체 프로젝트 또는 기존 문서를 삭제하지 않는다.
2. UE 5.8 Development Editor x64로 빌드한다. 에디터 실행 후 PIE 미실행 상태에서 Output Log에 `Ravs.PlayDemo`를 입력한다.
3. 기존과 같이 같은 프로세스의 Client 1 + Dedicated Server로 수동 R14 데모가 시작한다. 기본 카메라 MID, 서버 표시 및 Trail ON. 게임 뷰포트에 키보드 포커스를 준다.

| 키 | 기능 |
| --- | --- |
| C | MID → FAR → NEAR → MID. WASD 해제 및 현재 손실/복구 종료 후 변경. |
| V | 서버/Root/Native/Display 표시 및 전체 궤적 ON/OFF |
| X | Trail만 ON/OFF (링과 서버 와이어프레임은 유지) |
| B | 기록된 Trail 삭제 (현재 위치 표시 유지) |
| 3 / 6 / 7 / 8 / 9 | R0 / R10 / R12 / R13 / R14 |
| [ / ] | 전체 RAVS 모드 순환 |
| T / Y / U / I / R | 기존 손실 조작 유지 |
| 1 / 2 | CMC 모드 복귀 (새 시각화는 수동 Mover/RAVS 전용) |

카메라 설정: 지면 법선 기준 17.5°, UE Pitch -72.5°, FOV 65°, Spring Arm 700/1100/1700cm. 카메라 충돌에 따라 실제 거리가 짧아질 수 있다. 수동 카메라의 yaw는 컨트롤러 입력을 따른다. 회전/시점 변경을 수반한 로그는 기존 정량 결과와 직접 비교하지 않는다.

| 색 | 표시 |
| --- | --- |
| 자홍색 | Dedicated Server 현재 권위 캡슐, 발 기준 링/Trail 및 Display 연결선 |
| 빨간색 | 클라이언트 Mover Root(충돌/예측 위치) |
| 파란색 | Mover Native Visual Anchor |
| 초록색 | RAVS 최종 Display |

발 기준 링은 서로 다른 반지름으로, Trail은 서로 다른 굵기로 겹침을 구분한다. Trail은 최근 3초, 최대 30Hz로 저장하고 최신 위치를 연결한다. 발 뼈 궤적이 아니며 점프 시 높이도 따라간다. 서버 캡슐을 찾지 못하면 자홍색 표시 및 기록을 제거하고 unavailable을 표시한다. 자홍색은 권위 월드의 관측 시점 위치이며 네트워크를 통해 수신한 snapshot 또는 같은 시뮬레이션 프레임의 예측 오차가 아니다.

### 수동 검증 체크리스트

- [ ] 정상 통신 정지 상태: 캡슐과 네 가지 링이 겹쳐도 색과 반지름으로 구별되는지 확인.
- [ ] C 세 번: 먼/가까운/중간 시점으로 전환되고 각도는 일정한지, 마우스 yaw 및 WASD가 일치하는지 확인.
- [ ] R0과 R14에서 같은 손실 설정을 T로 주입하고 전후 방향 전환: 서버-클라이언트 분리 및 복구가 보이는지 확인. 이동·롤백을 Trail이 표현하는지 확인.
- [ ] V/X/B, 알고리즘 변경 및 Pawn 교체: 잔상이나 이전 궤적이 남지 않는지 확인.
- [ ] 카메라 변경 직후 및 손실 발생 중: 시점 변경에 따른 가짜 롤백이 없는지, 복구 중 C가 거부되는지 확인.
- [ ] `Saved/Experiments/LocalRubberbandRavsDemo/<GUID>/manual_controls.csv`: `camera_preset` (1/2/3), `overlay_on`, `trails_on` 열 확인. `samples.csv`는 기존 스키마 유지.
- [ ] FPS/프레임 시간: V/X를 켰을 때와 껐을 때 비교. 디버그 렌더링 비용이 크면 정량 실험에는 사용하지 않는다.
- [ ] PIE 종료 후 `Ravs.RunMotionNano` 또는 필요한 기존 프로필로 회귀 확인. 자동 실험에서는 새 카메라·서버 Ghost·Trail을 사용하지 않는다. 기존 자동 실행 조건을 유지했는지 settings/log와 샘플 카메라 pitch로 확인한다.

UE 빌드와 PIE 실측은 아직 수행되지 않았다. 카메라 거리/FOV, Trail 시간/굵기 및 서버 색은 초기 조정값이다. 와이어프레임은 실제 반투명 캐릭터 복제 Mesh가 아니라 충돌 없는 디버그 표시다.

---

## v2.4.2 이후 — 데모 간소화 패치 (최신 조작 지침)

이 절은 위 수동 데모 조작표를 `Ravs.PlayDemo`에 한해 대체한다. 일반 비교 맵 PIE 및 `Ravs.Run*` 연구 경로는 기존 지침을 따른다.

### 실행과 조작

기존 프로젝트 백업 → 에디터 종료 → 누적 패치 ZIP의 `Source/`, `docs/` 덮어쓰기 → UE 5.8 Development Editor 빌드 → Output Log에서 `Ravs.PlayDemo`. 기본 R14, Middle 카메라, Ghost/Trail ON, 자동 손실 ON.

| 키 | 동작 |
| --- | --- |
| WASD | 이동 |
| Q / E | R0 ↔ R13 ↔ R14 순환 (이전 / 다음, 양 끝 순환) |
| C | Middle → Far → Near → Middle |

손실 진행 중 입력한 전환은 예약된다. 손실 복원 후 최소 0.75초 경과 및 캐릭터/카메라 추가 보정 오프셋 0.5cm 미만에서 반영한다. C는 WASD 해제도 필요하다. 예약 동안 새 손실을 억제한다. RAVS 변경은 현재 위치를 리셋하지 않고 Trail과 계측 구간만 새로 시작한다. 이전 데모 키(숫자, 대괄호, T/Y/U/I/R/V/X/B, 연구 실행 키)는 이 실행 경로에서 처리하지 않는다.

### 자동 손실과 Trail

- 최초/다음 판단 대기: 3~7초 균등 무작위. 대기가 지나도 이동 입력과 복구 안정 조건이 충족될 때만 판단한다. 카메라/알고리즘 전환 후 대기를 다시 설정한다.
- 판단마다 70% 손실, 30% 정상 유지. 손실이면 TX/RX/BOTH 및 100/250/500/1000/1200/1500ms 각각 균등 선택, 해당 방향 100% 패킷 손실. 연속 중첩하지 않으며 종료 시 기존 설정으로 복원한다. 유효한 클라이언트 Pawn/NetDriver를 잃으면 손실 복원. 적용 실패 시 자동 손실 중단 후 HUD/로그에 표시.
- `ravs.Demo.TrailSeconds 5` : Trail 최대 기록 시간 5초. PIE 중에도 콘솔로 변경 가능. 기본 3초, 0.25~10초 범위로 제한. 시간 기준이며 공간상의 미터 단위 제한은 아니다. 최대 점 수는 ceil(초×30)+2, 계층별 적용. 이전 네 색상과 서버 권위 표시 유지.
- `ravs.Demo.Seed 12345` : PIE 실행 전 입력하여 난수 시드 지정. `ravs.Demo.Seed -1` : 새 PIE마다 새 시드(기본). 다음 실행부터 적용. 지속 설정이 필요하면 프로젝트 `Config/DefaultEngine.ini`의 기존 또는 새 `[ConsoleVariables]` 섹션에 `ravs.Demo.TrailSeconds=3.0`, `ravs.Demo.Seed=-1`을 추가할 수 있다. 프로젝트 설정 파일은 이 패치에서 덮어쓰지 않는다.
- HUD는 알고리즘 이름, 네트워크 상태/현재 burst 방향과 설정 지속 시간, 카메라, 키 안내만 기본 표시. 추가로 전환 대기 및 서버/CSV/손실 오류를 표시. UE on-screen debug message 방식 유지.

### 로그와 재현성

`Saved/Experiments/LocalRubberbandRavsDemo/<GUID>/manual_controls.csv`의 기존 열 뒤에 `random_seed,decision_index,decision_loss,next_delay_s,trail_seconds` 추가. `decision_index=0`은 아직 판단 없음; `decision_loss`는 최근 판단에서 손실을 선택했는지 여부이며 실제 burst는 `burst_active`/`actual_tx`/`actual_rx`로 확인. SKIP 시 selected_ms/direction은 이전 선택값 유지. next_delay_s는 마지막 예약 대기 길이(남은 시간이 아님). Output Log에 판단마다 LOSS/SKIP/FAILED 및 방향·지속 시간 기록. 동일 시드는 손실 선택 순서를 재현할 수 있지만 입력, 스케줄 및 프레임 차이가 있어 정확히 같은 네트워크 타임라인이나 동작을 보장하지 않는다. 정량 비교는 고정 시나리오 `Ravs.RunFinalConfirm` 등 기존 연구 명령 사용.

### 검증 체크리스트

- [ ] R14 시작, E→R0→R13→R14, Q 역순. 기존 숫자 키 및 T/R/V/X/B에 의해 데모 상태가 바뀌지 않는지 확인.
- [ ] WASD 이동 중 손실과 SKIP이 모두 발생하고 방향/시간이 다양하며, 손실 종료 후 TX/RX 설정이 복원되는지 확인. 정지 중 신규 손실 시작 없음.
- [ ] 손실 도중 Q/E/C 입력: 복구 후 알고리즘 전환, WASD 해제 후 카메라 전환. 예약 중 새 손실 없음.
- [ ] Trail 1초/5초/10초와 범위 밖 값 테스트, 이전 점 제거 및 항상 표시, 알고리즘 변경 시 초기화.
- [ ] 고정 시드로 두 세션의 판단 순서 비교(시간과 움직임은 동일 보장 아님). CSV 및 Output Log에서 SKIP/LOSS 구별, 종료 후 네트워크 설정 복원 확인.
- [ ] `Ravs.RunFinalConfirm` 90회 또는 기존 소규모 프로필 회귀 테스트. 정량 실험 카메라/손실 조건/CSV 스키마가 이전과 같은지 확인.

현재 UE 빌드/PIE 테스트는 수행되지 않았다. 이 지침의 검증 항목은 실제 에디터에서 확인해야 한다.

## TX Foundation — 데모 및 자동 실험 (2026-12-06)

이 절은 앞선 Simplified Demo의 손실 방향 설정을 대체한다. 이전 절은 개발 이력으로 보존한다.

### 데모

`Ravs.PlayDemo` 실행. WASD 이동, Q/E 알고리즘 전환(R0/R13/R14), C 카메라 전환. 손실 발생 여부/시간은 이전과 동일하게 무작위화하되 방향은 TX 고정. 선택된 burst 동안 클라이언트 outgoing loss 100%, incoming 0%, 서버 loss 0/0을 기대한다. 3~7초 대기, 이동·복구 상태에서 70% 손실/30% skip, 지속 시간 100/250/500/1000/1200/1500ms. 서버 또는 클라이언트의 예기치 않은 손실 설정 발견 시 자동 주입 중단 및 HUD/Output Log 안내. 이는 다른 네트워크 에뮬레이션을 동시에 조작하는 용도가 아니다. `ravs.Demo.TrailSeconds 3`, `ravs.Demo.Seed -1` 설정 방식 유지. Seed는 새 버전 내 선택 재현용이며 구버전과 동일 순서를 보장하지 않는다.

### 고정 자동 실험

PIE를 종료하고 Output Log에서 `Ravs.RunTxFoundation` 실행. 기존 비교 맵과 고정 60Hz NP/120FPS 상한/Visual camera 설정을 재사용한다. 기존 90회 `Ravs.RunFinalConfirm`과 별도 명령이다. 실험 중 키 입력 또는 외부 NetDriver 변경은 금지. 필요하면 O 키 또는 PIE 종료로 중단하며 불완전 결과는 status.txt를 확인한다.

| 이동 패턴 | 초기 입력 | 2.65초 이후 |
| --- | --- | --- |
| STRAIGHT | 전진 | 전진 유지 (sham intent event) |
| TURN90 | 전진 | +90도 |
| REVERSE | 전진 | 180도 |
| STOP | 전진 | zero intent |
| START | 정지 | 전진 시작 |
| ZIGZAG | 전진 | +90도(2.65s), -90도(2.80s), 180도(2.95s) |

모든 각도는 시작 yaw 기준 절대 방향. 각 패턴에서 N0(손실 없음), TX0500(500ms), TX1200(1200ms)를 각각 비교. TX는 client outgoing 100% loss, incoming 0%. 정상 대조군은 동일한 입력 시점에 sham 이벤트만 기록. 2.5초 손실 시작(실제 적용 시각부터 지속 시간 계산), 5.5초 입력 해제, 7.5초 trial 종료. 각 시점 허용 지연 35ms(초과 시 중단; frame/wall-clock 기반으로 실제 이벤트 시간은 로그 확인). START는 1.5초에 초기 정지, 4.5초에 전진 여부를 검사; 나머지는 1.5초에 초기 전진 검사. 방향별 후기 경로 충돌은 별도 실측 검토 필요. 6×3×3×3=162회; 54개 조합에 각 3회. 반복과 조건별 모드 순서를 회전한다. 모든 조건은 매회 새 Pawn을 사용한다.

### 출력 경로

`Saved/Experiments/LocalRubberbandRavsTX/<GUID>/`

- `status.txt`, `settings.txt`: 실행 상태 및 조건 기록. complete만 완주로 판단.
- `trial_metrics.csv`, `matrix_summary.csv`: 기존 방식의 2.4~5.5s 최대 카메라 프레임 간 XY 이동량, 평균 dt, rollback 횟수 및 조건별 중앙값과 R0 대비 감소율. 0 기준값이면 감소율 NA. 카메라 이동량에는 의도된 정상 이동도 포함되므로 N0 및 입력 로그와 함께 해석한다.
- `RAVS/auto_events.csv`: trial 시작/종료, burst_start/end, sham_start, tx_initial_intent, tx_intent_change, release, 설정 및 중단 원인. `tx_initial_intent`의 repeat 값은 1~3.
- `RAVS/samples.csv`, `RAVS/mover_rollbacks.csv`: 기존 스키마 유지. `script_intent_*`는 실제 스크립트의 최신 지정 방향, `sim_intent_*`는 읽어온 Mover 상태. 기존 `auto_input`은 W/S 키 방식 용도이므로 TX 프로필의 의도 판정에는 사용하지 않는다. 서버/Root/Native/Display/Camera 위치 및 복구 값으로 추가 지표를 분석 가능.
- `RAVS/tx_input_ticks.csv`: time_s,trial,condition,trial_time_s,role,server_frame,base_ms,step_ms,resim,burst_active,input_x,input_y,input_z. Mover OnPreSimulationTick에서 전달받은 Cmd의 실제 MoveInput. 클라이언트와 서버의 동일 server_frame 및 resim 상태를 고려하여 비교; wall-clock 동시 샘플의 위치 차이는 동시간 시각화 격차이지 동일 simulation frame의 오차와 동일하지 않다. NA는 입력 데이터 없음, resim=1은 재시뮬레이션, burst_active는 관찰 시점에 주입 중인지 여부이지 특정 패킷의 손실 판정이 아니다.

### 검증 순서

1. Development Editor 빌드. `Ravs.PlayDemo`에서 TX 외의 손실이 발생하지 않는지 manual_controls.csv/Output Log로 확인. Ghost·Trail·카메라와 Q/E 유지 확인.
2. 자동 명령 실행. 초기 STRAIGHT/N0 등 이동 경로와 맵 경계, START/STOP/방향 전환 의도를 검토. 중단 시 status 및 auto_events 원인을 확인하고 해결 후 새 GUID로 재실행.
3. complete인 경우 162개의 trial_complete, 54개 요약 행, 조합별 n=3, 정상 54회, TX burst 108회, RX/BOTH 없음, pre-sim 양측 입력 데이터 및 raw sample 유효성 확인. 정상 대조군과 비교하여 rollback/최대 카메라 이동량 외에 최대 Root-Server 격차, Display-Root 격차, 복구 지연, 충돌 여부를 분석한다. 무조건 rollback이 발생한다고 가정하지 않는다.
4. 기존 `Ravs.RunFinalConfirm` 회귀 검증은 별도 수행. 이번 패치는 기존 실측 파일을 변경하지 않는다.

과거 독립 테스트 `test_ravs_tx_plan.cpp`는 현행 ZIP에 없다. 현재 이동 테스트는 `python Scripts/Tests/RunMovementTests.py`로 실행한다. 이 테스트는 계획의 조합과 반복, 입력 시간 및 패턴을 검증하며 UE 런타임 테스트가 아니다.

## Intent Probe v0.1: 실제 조작감 검증

### PIE

1. 기존 PIE를 종료하고 패치를 덮어쓴 후 Development Editor 빌드.
2. Output Log에서 `Ravs.PlayIntentProbe` 실행. R0부터 시작. 장애물이 없는 넓은 구간에서 W를 누른 채 이동 속도를 충분히 올린다.
3. W를 유지하고 T를 한 번 누른다(입력 방향 속도 300cm/s 이상 필요). 0.5초 동안 표시만 100cm 앞서도록 만든 후 0.8초 시점에 인위적 보정을 적용하며 총 1.8초 동안 기록한다. 방향 유지 권장. Q/E는 에피소드가 끝난 뒤 R0/R14/R15 순환. 각 모드를 2~3회 직접 비교하되 정상 이동 구간으로 돌아와 반복한다.
4. R0는 실제 Mover가 가상의 rollback을 처리한 결과가 아닌, 인위적으로 생성한 visual lead를 추가 보정 없이 제거하는 대조군이다. R14도 카메라 보정이 비활성화된 캐릭터 코어 비교이다. 네트워크 검증으로 해석하지 않는다.
5. `Saved/Experiments/RavsIntentProbe/<GUID>.csv`에 프레임별 실제 Root/Native, 가상 Native, Display, 입력/속도, offset/limit/deadline/blocked/real rollback 기록. 실제 Rollback, 50ms 초과 Tick, 충돌 안전 차단, 중도 종료 시 `.csv.partial` 파일은 제외하고 Output Log를 확인한다. 실제 네트워크 장애 주입은 하지 않으며 TX/RX 손실 설정이 0이 아니면 실행을 제한한다. UE 컴파일/PIE 검증은 아직 필요.

### 독립 계산 실험 (병렬 가능)

프로젝트 루트에서 C++17 컴파일러 사용. MSVC Developer Command Prompt 예:

```bat
cl /std:c++17 /EHsc /O2 Tools\\Ravs\\intent_probe.cpp /Fe:intent_probe.exe
python Tools/Ravs/run_intent_probe.py --exe intent_probe.exe --workers 4 --out Saved/Experiments/RavsIntentProbe/synthetic.csv
```

GCC/Clang 예:

```sh
g++ -std=c++17 -O2 Tools/Ravs/intent_probe.cpp -o intent_probe
python Tools/Ravs/run_intent_probe.py --exe ./intent_probe --workers 4 --out Saved/Experiments/RavsIntentProbe/synthetic.csv
```

조건: R0/R14/R15, 50/100/180/300cm, 0/300/500cm/s, 60/120FPS. 결과는 역방향 거리, 최대 프레임 이동, 보정 후 최대 offset, 첫 0.5cm 이내 시점, 최저 전진 속도, hard deadline 여부. 정지 속도 0 조건에서 역방향은 고정 +X 기준이며 입력 위반으로 해석하지 않는다. 300cm는 안전 cap을 넘는 수치 모델의 한계 사례로 실제 PIE probe에서는 사용하지 않는다. 병렬 worker는 독립 실행 파일만 실행하며 결과는 단일 프로세스에서 결정적 순서로 저장. 병렬 PIE 실험이 아니다.


## Intent Probe v0.1.2 — 시각화

- v0.1의 Ghost/Trail 숨김 설정을 대체한다. `Ravs.PlayIntentProbe`에서 자홍 Server, 빨강 Root, 파랑 Native, 초록 Display 링과 최근 3초 Trail을 항상 표시한다. `ravs.Demo.TrailSeconds 3` (0.25~10초)로 유지 시간을 변경할 수 있다. Q/E 전환 시 기존 history를 초기화하되 T 보정 자체에서는 유지한다.
- Probe는 시각적 인위 보정만 발생시키므로 서버와 Root는 인위적으로 이동하지 않는다. 파랑은 실제 Native이며 가상 Native가 아니다. 초록 Display에서 인위적 선행 표시와 복구가 나타난다. 별도의 CSV recorder는 변경하지 않는다. 기존 실제 TX 데모와 자동 실험도 변경하지 않는다.


## Live TX Demo 통합 (Intent Probe v0.1.3)

최신 데모는 Ravs.PlayDemo (기존 Ravs.PlayIntentProbe도 동일한 데모 실행). WASD 이동, Q/E R0/R14/R15, C 카메라. 자동 TX 손실 기존 설정 유지. 자홍 서버, 빨강 Root, 파랑 Native, 초록 Display. Trail 최근 3초 기본. T 인위적 보정 없음. R15 실제 네트워크 성능 미검증. 자동 실험은 기존 명령과 조건 그대로.


## 2026-12-07 — 단일 TX 복구 구조로 정리 (TX-RECOVERY-CLEANUP-20261207)

이전 R0~R15 및 자동 비교 실험은 연구 이력으로만 남긴다. 현재 실행 방법 및 한계는 `05_TX_Recovery.md`를 기준으로 한다. 기존 명령과 실험용 코드는 삭제되었다. 기존 Content와 과거 결과(Saved)는 유지한다.

- `Ravs.PlayDemo` 단일 데모: WASD, C, 자동 TX Loss, 4색 Ghost/Trail.
- Mover/Network Prediction의 네이티브 60Hz 예측과 서버 시뮬레이션 유지. 데모 내 Time Dilation 비활성화, 최근 12개 입력 중복 전송, 복구 입력 버퍼 임계 2. PIE 종료 시 설정 복원.
- 소비된 입력의 sequence를 서버가 소유 클라이언트에 복제한다. ACK 정체 150ms는 입력 소비 정체 추정이며 패킷 손실 확정 신호가 아니다. ACK 진행 재개 이후 350ms 이내 실제 rollback으로 생긴 잔여 XY 오차에만 제한된 시각적 오프셋을 적용한다.
- 서버 권위 위치를 클라이언트 좌표로 대체하거나 과거 게임 판정을 뒤집지 않는다. 장시간 손실 전체 입력의 재전송·과거 시점 복구는 구현하지 않는다. 기본 엔진 보정은 손실 중에도 발생할 수 있다.
- 입력 상태머신 독립 C++17 테스트 통과. UE 5.8 컴파일/PIE, 패킷 전송 비용, 조작감 개선 여부는 미검증.


---

## 2026-12-07 — 현행 실행 절차 (통합본)

1. ZIP을 새 폴더에 풀고 UE 5.8 Development Editor를 전체 빌드한다. 엔진/플러그인 설치 필요. 기존 프로젝트 Saved에는 덮어쓰지 않는다.
2. 수동 데모: 에디터 Output Log `Ravs.PlayDemo`. WASD 이동, C로 3단계 거리 변경. `ravs.Demo.TrailSeconds 3` (0.25~10), `ravs.Demo.Seed 12345`(기본 -1, 난수). 에디터 Stop으로 종료.
3. 자동 순차: 에디터 Output Log `Ravs.RunTxTests`, 중단 `Ravs.StopTxTests`. 모든 에디터를 닫고 프로젝트 루트 PowerShell에서 병렬 실행:

```powershell
& "C:\Program Files\Epic Games\Engines\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" .\Scripts\Experiments\B_OwnerRecovery\run_tx_parallel.py --workers 2
```

Python이 PATH에 있으면 `python .\Scripts\Experiments\B_OwnerRecovery\run_tx_parallel.py --workers 2`도 가능. 설치 경로가 다르면 Python 경로와 `--editor`를 지정. Worker 1~4, 기본 포트 17800부터 10씩 증가, `--base-port`, `--workspace`, `--keep-workers` 옵션. 기본 Worker 2개, 동일 패턴/반복의 3조건은 같은 Worker. 자동 실행기는 빌드된 프로젝트의 독립 복사본을 사용하고 Saved/Intermediate/DDC는 복제하지 않는다. Ctrl+C 중단 가능, 실패 시 복사본 보존. 평가 완료는 통과와 다르다.

### 54회 계획 및 결과
STRAIGHT/START/STOP/TURN90/REVERSE/WALL × Normal/TX250ms/TX1200ms × 3반복. 준비 1초, t=1 손실 시작, t=1.10 입력 전환, t=3 해제, t=6.5 종료. 새 PIE마다 시작. 벽 fixture는 서버/클라이언트 양쪽 동일 위치. 직접 키를 누르지 않는다. 순차 `Saved/TxTests/<GUID>/`, 병렬 `Saved/TxParallel/<실행ID>/`에 meta/samples/client_inputs/server_inputs CSV, Worker log, manifest, summary 저장. 폴더 전체 보존. 분석 재실행:

```powershell
python Tools/Analysis/B_OwnerRecovery/analyze_tx_tests.py "Saved/TxTests/<GUID>" --out tx_test_summary.csv
```

병렬의 경우 `worker_00/<GUID>`와 `worker_01/<GUID>`를 둘 다 인수로 전달. 중복 case 거부. 시작/계측 실패 시 Worker 중단. `validation_complete`는 평가 완료이며 통과 여부는 verdict 참조.

### 판정 기준(변경 없음)
- 최대 샘플 간격 50ms 이하, 중앙 FPS 55 이상, 입력 매칭 및 데이터 검증 필수.
- 손실 전체 구간의 60Hz 보간 경로 길이 오차 ≤max(5cm, 정상 경로의 5%), 최대 속력 오차 ≤max(25cm/s, 정상 최대 속력의 5%), 최대 상대 경로 오차 ≤max(5cm, 정상 경로의 5%). 복구 구간 최대 표시 속력 ≤MaxSpeed+625cm/s(코드의 보정 상한과 별개인 기존 판정). 최종 Display-Native/Display-Root/Root-Server 각각 1cm 이내, ACK 진행 및 복구 종료 관측. 벽 테스트 접촉 관측과 샘플 관통 ≤2cm. 서버 번호 역행/프레임 중복/입력 내용 불일치 0. 방향 반응 시간은 별도 보고.
- `BASELINE_OK`는 정상 대조군, `PASS_TARGETS`는 손실 목표 통과. `CHECK` 및 `INVALID_*`, `NO_BASELINE`, `INCOMPLETE`는 통과 아님. 정상 backlog·거리와 독립 이동 진단은 추가 지표이며 통과 기준에는 포함되지 않는다. 입력 관측은 경로 승인과 다르다.
- 카메라 핫픽스 후에는 정상 직선·방향 전환·손실/복구·C키·벽 근처의 시각 검증을 수행한다. 기존 실측 CSV는 카메라 자체를 기록하지 않는다.


---

## AMR v0.1 — 현행 PlayDemo (2026-12-07)

새 증분 패치 적용 및 전체 C++ 빌드 후 `Ravs.PlayDemo`. 기본 AMR ON / 랜덤 OFF, F=TX1200ms, G=TX250ms, M=AMR ON/OFF, R=랜덤, C=카메라. 기존 시각 완화와 동일 pawn으로 비교한다. 자홍 서버 위치와 노랑 검증 목표를 구분한다. [새 실행·검증 가이드](07_AMR_PlayDemo.md)가 PlayDemo 실행에 우선한다. `Ravs.RunTxTests`는 기존 AMR OFF 54회 기준선이며 AMR 신규 정량 실험과 구분한다.

### AMR v0.2 수동 PlayDemo
기존 자동 54회는 AMR OFF 유지. `Ravs.PlayDemo`에서 AMR ON/OFF를 별도 시험한다. Floor Static 평지에서 F 1200ms, G 250ms; S→D, S 유지, D→S, 정지와 벽 접근을 비교한다. HUD queue 완료/중단 사유와 실제 자홍/녹색 위치, 노란 예상 경로 및 하늘색 표시 속도 화살표 확인. 동시 동일 입력 ON/OFF 비교 기능은 아직 없다. 루트 README v0.2 참조.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

### 현재 실행

기존 맵의 Floor Mobility=Static 확인, Development Editor Win64 전체 빌드. `Ravs.PlayDemo`는 수동 검증. 자동 실행 전 PIE 종료, 손실/입력에 개입하지 않는다. 먼저 수동 AMR에서 `[AMR PIR] generated movement hook bound=1`과 실제 이동 확인.

- `Ravs.RunTxTests`: 이전 54회 AMR OFF, 6.5초 관측 유지.
- `Ravs.RunAmrTests`: 6 패턴(STRAIGHT, START, STOP, TURN90, REVERSE, WALL) × 3 네트워크(정상 sham, TX 250ms, TX 1200ms) × 3 반복 × OFF/ON = 108회. 매 case fresh PIE, 같은 입력 스크립트, 독립 실제 실행(동일 패킷/프레임 보장 아님). case ID=기존 ID×2+mode(OFF=0/ON=1). t=1 손실, t=1.10 전환, t=3 입력 종료, t=16.5 측정 종료. AMR 모드/복제 generation 일치 후 시작. 네트워크 mismatch 등 인프라 실패 시 worker 중단. `Ravs.StopTxTests`는 양쪽 suite 중단.
- 결과: `Saved/AmrTests/<GUID>/case_NNN_{meta,samples,client_inputs,server_inputs}.csv`, `suite_status.txt`. 아래 명령의 경로는 실제 GUID로 교체.

```powershell
python Tools/Analysis/B_OwnerRecovery/analyze_amr_tests.py "Saved/AmrTests/<GUID>" --out "Saved/AmrTests/<GUID>/amr_test_summary.csv"
```

병렬 실행: 기존 runner에 `--amr` 추가. Editor 전부 종료 후 프로젝트 루트에서 실행. 엔진 설치 경로가 기본과 다르면 `--editor`로 지정. 기존 `--workspace`, `--base-port`, `--keep-workers` 유지.

```powershell
python Scripts/Experiments/B_OwnerRecovery/run_tx_parallel.py --amr --workers 2 --timeout 5400
```

`Saved/AmrParallel/<run>/`에 worker CSV/로그/manifest, `amr_test_summary.csv`, `amr_test_summary_pairs.csv` 생성. 기존 TX runner는 `--amr` 없이 동작. 1~4 worker 지원; 동일 pair 및 정상망 reference는 동일 worker. 원본 Saved는 복제하지 않으며 실패 시 worker 폴더 보존.

### 지표
- Queue 완료 시간(Applied), 최종 status, missing/replaced, 남은 debt 및 signed net progress, server gap 순변위.
- Root/Display 대 서버 3D 거리 최대/최종/시간적분(AUC), 입력 종료 이후 최종 연속 동기화 구간 시작의 손실 종료 기준 시간(미수렴은 빈 셀), fallback 샘플 수.
- 동일 mode/pattern/repeat 정상망 sham 대비 서버 수평 최종 순변위 오차. 경로 전체 손실이나 개선율이 아니라 끝점 오차다. OFF/ON 차이=ON-OFF, 작을수록 좋은 오차/시간 지표에 한해 음수 개선. 독립 실행이므로 실측 시작 시각 및 프레임 차이가 남는다.
- `MEASURED`는 측정 유효성이지 알고리즘 성공 판정 아님. 누락/중복/모드/조건/시간/샘플 간격/손실 플래그 위반은 분석 실패, rejected/no gap/미수렴은 유효한 결과로 포함. 자동 suite의 실제 UBT/PIE 실행은 아직 미검증.

---

## 2026-12-07 — 중간 점검 Native vs AMR (최신)

[08_AMR_Checkpoint_OBS](08_AMR_Checkpoint_OBS.md)의 설치·실행 절차를 따른다. `Ravs.RunAmrCheckpoint` 또는 `python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --pair 35 --repeats 1`로 2회 pilot. 전체 252회, `--record --repeats 1`은 84회 및 비교 영상 42개. 과거 `Ravs.RunAmrTests` 108회 OFF는 visual-only로 유지, 신규 OFF와 혼동 금지. PlayDemo M은 Native/AMR. 정상 sham은 1200ms 입력 시간표, 250ms 정상 대비 경로 오차는 계산하지 않는다.
