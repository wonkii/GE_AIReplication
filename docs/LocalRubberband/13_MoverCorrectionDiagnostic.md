# Mover 보정 진단: 내부 원인 → 실제 상태 변화 → 스무딩 → 조작감 지표

## 목적과 범위

J 실험(80회)에서 같은 정도의 동일 프레임 위치 차이에도 송신 단절과 양방향 단절의 화면 이동량이 달랐다. 기존 CSV의 `resim` 및 `first_resim`은 모두 0이었다. 이번 H/G 진단은 동일 Mover Pawn의 기존 이동 및 권위 로직을 유지하고, 단계별 위치·입력·시간축·presentation을 관측한다. 새 correction smoothing 알고리즘은 도입하지 않는다.

이 패치는 UE 5.8 공개 API 및 기존 프로젝트 소스에 기반한다. 설치된 UE 엔진의 실제 함수 본문이나 에디터 빌드/런타임은 작성 환경에서 검증할 수 없었다. `ShouldReconcile` 실제 인자와 결과를 직접 후킹하지 않는다. 이를 완료한 것으로 보지 않는다.

## 1. 실행 (기존 DirectionDuration J 패치 위에 덮어쓰기)

1. 에디터 종료 후 ZIP의 Source/Scripts/docs를 프로젝트 루트에 병합한다. Development Editor 빌드. 맵 재생성 불필요.
2. `Lv_LocalRubberbandCompare`, Play As Client, 클라이언트 1명, Run Under One Process ON, PIE Network Emulation OFF. 키 입력 없이 실행. 기존 N/O/K/J 기능 유지.
3. Project Settings → Network Prediction → Preferred Ticking Policy = Fixed. Fixed Tick Frame Rate, Input Send Count, Maximum Remote Input Fault Limit 등은 모든 그룹에서 동일. 실제 엔진 고정 프레임 설정, 프레임 제한도 유지한다.
4. 아래 3개 세션을 별도로 실행한다. 각 세션은 H 또는 G 한 번 누르면 18회 자동 진행, 다시 누르면 중단. `AUTO COMPLETE` 후 PIE를 멈추고 다음 설정으로 진행한다. 설정 변경을 위해 에디터 재시작이 요구되면 재시작. 실험 중 np.DisableSmoothing은 0 유지.

| 그룹 | Enable Fixed Tick Smoothing | 키 | 카메라 부착 |
|---|---|---|---|
| M0 | OFF | H | Capsule |
| M1 | ON | H | Capsule |
| M2 | ON | G | Mesh (KeepWorldTransform으로 기존 월드 위치 유지 후 부착) |

H/G는 설정을 강제로 바꾸지 않는다. 실제 월드 매니저 설정을 기록하며 Fixed가 아니거나 클라/서버의 smoothing 설정이 다르거나 G에서 OFF이면 중단한다. G는 로컬 카메라 부착만 달라진다. Mesh 회전/부모 변환이 카메라에 미치는 영향까지 포함하는 비교이므로 순수한 위치 추적 효과만으로 단정하지 않는다. 실제 `FinalizeSmoothingFrame` 호출 여부는 별도 내부 트레이스로 검증한다. 화면 기록은 게임 스레드 프레임 끝이지 렌더 스레드 제출/디스플레이의 픽셀 실측이 아니다.

## 2. 6개 조건 × 3회 × 3그룹 = 54회

- N0_A000: 정상 직진 대조군 (직진의 정상 baseline)
- N0_A180: 정상 반전 대조군
- TX0500_A000: 송신 0.5초 손실 / 직진 유지
- TX0500_A180: 송신 0.5초 손실 / 반전
- BOTH0500_A180: 양방향 0.5초 손실 / 반전
- TX1200_A180: 송신 1.2초 손실 / 반전

기존 J와 같은 7.5초 일정: 2.5초 장애 시작, 2.55초 방향 전환, 5.5초 입력 해제. 실제 설정 적용 시점은 auto_events에 기록. 그룹별 135초 순수 이동, 준비 시간 제외 전체 405초. 각 trial 새 Pawn, 기존 500cm/s 설정, 균형 순서 반복. 정상 직진과 반전을 따로 두기 위해 기존 제안 5조건에 대조군 하나 추가했다. 실제 패킷 도착 시각은 에뮬레이션 설정 시각과 동일하지 않다.

## 3. 기록 파일

`Saved/Experiments/LocalRubberbandMoverDiagnostic/<GUID>/`

- `auto_events.csv`: 실험 설정, turn, fault, release, 완료. `diag_settings` 행에서 M0/M1/M2를 자동 식별.
- `samples.csv`, `simulation_ticks.csv`, `mover_rollbacks.csv`: 기존 J 호환 계측 (H/G에서도 저장).
- `diagnostic_phases.csv`: 신규 단계별 로그. 전역 엔진 프레임, callback 순번, 벽시계, trial, role, phase.
  - `pre_sim`: 서버/클라의 콜백에 전달된 실제 FMoverInputCmdContext, FMoverTimeStep. 이전 GetLastInputCmd 캐시로 입력을 추정하는 것과 다름.
  - `post_sim`: Tick 콜백과 당시 Root, Mesh, cache frame. 이것은 실제 ShouldReconcile 인자나 시뮬레이션 output 구조체가 아님.
  - `rollback`: 독립 rollback serial, invalidated frame 및 next frame.
  - `finalize`: 클라 `OnPostFinalize`의 sync 상태 위치/속도 및 컴포넌트 위치. 이 이벤트만으로 모든 재시뮬레이션 종료를 단정하지 않음.
  - `post_actor`, `end_frame`: 같은 엔진 프레임의 게임 스레드 단계별 위치 (실제 화면 픽셀은 아님).
  - `np_pending`, `np_offset`, `np_step_ms`: Network Prediction 매니저의 독립적인 로컬 pending frame과 서버 매핑 offset. `cache_frame`과 구분. 프레임 감소 + offset 변화가 관찰되더라도 인과성 확인은 엔진 소스/trace 필요.
  - `np_smoothing`, `np_disable_smoothing`: 실제 월드 설정 및 찾을 수 있는 경우 CVar 값(-1은 미확인).
  - `pending_sync_*`, `presentation_*`, `prev_presentation_*`: Mover backend의 읽기 API로 출력 단계에서 읽은 위치. NA는 읽지 못했거나 해당 상태가 없는 경우(0으로 처리 금지). Presentation은 보간 또는 스무딩 결과일 수 있으나 존재만으로 fixed smoothing 실행이 증명되지는 않음.

`resim`/`first_resim`은 raw 값을 그대로 유지하고 pre와 post 양쪽을 비교. 두 값이 다시 0이면 재시뮬레이션이 없었다고 간주하지 않는다. 롤백 이벤트와 동일 frame/time key의 반복 기록을 별도 관측 지표로 활용. 반복 기록은 엄밀한 재시뮬레이션 플래그가 아니다.

## 4. 엔진 소스/트레이스 (1~2번의 실제 내부 검증용)

권장: M1에서 PIE 시작 전 에디터 콘솔에 다음 명령을 실행한 뒤 H를 진행한다. 해당 빌드에서 지원되는지 `Trace.Status` 확인. 실행 완료 후 Trace.Stop. 프로젝트 Saved/Profiling의 파일을 보관. 트레이스 오버헤드가 의심되면 별도 진단 세션으로 진행하고 성능 수치와 섞지 않는다.

```
Trace.File MoverDiag_M1.utrace NetworkPrediction,Frame
Trace.Status
# 실험 완료 후:
Trace.Stop
```

Unreal Insights의 Network Prediction Insights plugin (지원 여부 확인)에서 Autonomous Proxy 인스턴스의 Sync/Aux, 입력, receive, rollback, pending frame을 확인한다. 실제 트레이스에 값이 제공되는지 설치 버전에 따라 검증 필요. `np.PrintReconciles 1`은 별도 짧은 진단에서 보조 로그로만 사용 (지원 여부 콘솔 자동완성 확인). 종료 후 `np.PrintReconciles 0`. 로그와 trace 활성화가 성능에 영향을 줄 수 있으므로 정량 비교 실험과 구분한다.

엔진 설치 경로에 있는 소스 위치와 관심 부분을 읽기 전용으로 인덱싱하는 스크립트도 제공한다. 프로젝트 루트에서:

```
python Scripts/Analysis/collect_mover_engine_context.py --context 4
```

기본 엔진 경로는 이전 빌드 로그의 `C:\Program Files\Epic Games\Engines\UE_5.8\Engine`. 다른 경우 `--engine "...\Engine"`. `Saved/Experiments/MoverEngineContext.txt` 생성. 엔진 파일은 변경하지 않는다. 소스/발췌를 공유할 경우 UE 라이선스 및 팀 접근 권한 준수.

실제 내부 비교 인자와 결과가 필요한 경우 디버거/엔진 트레이스에서 다음을 확인한다(실시간 중단은 정량 실험과 분리).

| 파일/함수 | 확인 대상 |
|---|---|
| NetworkPredictionService_Rollback.inl, ShouldReconcile 호출 위치 | 비교 대상 frame, predicted/authority sync 및 aux, 결과, rollback 시작/끝 local frame |
| MoverNetworkPredictionLiaison.cpp, ShouldReconcile/RestoreFrame/FinalizeFrame | SyncState, 위치/속도, 이동 상태, 복원 전후 동일 목표 frame |
| NetworkPredictionWorldManager.cpp | FixedTickState.Offset 변경 원인, PendingFrame 변화, 서비스 실행 순서 |
| MoverComponent.cpp | 콜백에 전달되는 TimeStep의 resim 플래그 생성/전달 위치 |
| NetworkPredictionService_Smooth.inl, UpdateSmoothing/FinalizeSmoothingFrame | 실제 스무딩 서비스 실행, 보간 두 상태/alpha, offset 변화 |
| MoverNetworkPredictionLiaison.cpp, FinalizeSmoothingFrame | 실제 presentation 입력 및 Mesh 반영 여부 |

정확한 내부 코드 순서·실제 비교값·최종 재조정량은 설치된 엔진 소스/trace를 확인하기 전까지 미확정. 디버거가 optimized out으로 값을 표시하지 못하면 소스 엔진 계측/재빌드가 별도로 필요할 수 있다. 기존 엔진 바이너리의 소스를 단순히 수정하는 것은 계측이 되지 않는다.

## 5. 분석

프로젝트 루트에서 각 세션 폴더를 인자로 전달 (공백 경로는 따옴표):

```
python Scripts/Analysis/analyze_mover_diagnostic.py "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M0_GUID>" "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M1_GUID>" "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M2_GUID>" --out "Saved/Experiments/diagnostic_comparison.csv"
```

18회 순서/완료, 설정, 장애 적용 기간, 단계별 coverage, 순번/프레임 누락을 검사. 누락은 오류로 처리하며 부족한 데이터로 결과를 확정하지 않는다. 각 폴더에 trial/condition metrics 및 interval CSV. 설정이 다르면 그룹 비교를 거부한다. presentation NA는 허용하고 유효 샘플 수 별도 출력.

분석 관계:
- 위치 변화 분해: 동일한 두 관측 시점에서 ΔPvisual = ΔProot + Δ(Pvisual-Proot). 수평 평지에서 사용. 항등식 자체는 보정 원인의 예측 모델이 아니다.
- `pending_delta`, `offset_delta`, `cache_frame_delta`, `rollback_delta` 별도 분류. 프레임 번호의 감소가 모두 rollback이라고 단정하지 않음.
- 동일 pending/offset/cache frame/time의 finalized sync 위치 수정량(관측 proxy). 이것은 실제 엔진 내부 순수 재조정량과 구분.
- 실제 end-frame 최대 Root/Mesh/Camera 이동, presentation–root/mesh 위치 차이, post_actor–end_frame 차이, 역방향/측면 누적 이동, 정상 sham 중앙값 초과량.
- 실제 turn 시점부터 100ms 창 24개, 동일 방향 대조군의 시각적 속도 벡터 중앙값을 빼고 최대 전진 속도 증가/감소, 측면 속도 편차 및 창 단위 가속도 차이를 계산. 정상 fixed tick 계단 이동을 속도 튐으로 세지 않도록 원 프레임 이동량과 병행. 100ms 창은 짧은 스파이크를 평균화하므로 두 지표 필요.
- `visual_root_horizontal_gap_max_cm`은 수평 단순 위치 차이(기본 Mesh의 수평 장착 오프셋이 없는 현 비교 Pawn). 다른 캐릭터/회전 및 base offset에는 별도 보정 필요.

사람이 실제로 느끼는 이질감 기준은 이번 기계적 지표만으로 검증되지 않는다. 이후 주관 평가/영상, 장애물과 전투 실험 필요.

## 6. 판정 기준

1. 동일 frame/time의 실제 입력 불일치와 rollback/프레임 매핑 변화가 관측되는가? raw resim flags와 이벤트가 일치하는가?
2. 엔진 내부 reconcile 입력/출력 추적이 가능한가? 가능하면 동일 목표 frame의 순수 보정 벡터 C를 도출. 그렇지 않으면 finalized snapshot revision 및 end-frame displacement라는 제한된 지표로 보고.
3. M0/M1에서 평지 정상 이동의 0/8cm 패턴과 Mesh/Presentation 차이, 장애 직후 큰 위치 변화가 달라지는가? M1/M2에서 카메라 차이는 무엇인가? 설정 ON만으로 실행을 보장하지 않음.
4. 보정 크기/방향과 기준 대비 시각적 속도/가속도/반대 이동을 분리 측정. 이로부터 적응형 알고리즘의 목표/제약 설정. 주관적 조작감은 후속 검증.

## 검증 상태

기존 Matrixx.csv 원본 재분석: 방향 전환 후 2.4초 구간, 30cm 초과 이동 95건 모두 롤백 카운터 증가 구간. 전체 수평 root/mesh 차이는 기록 정밀도 내 0. 새 패치에 대한 실제 UE 빌드와 실행, 엔진 내부 compare/trace, 실험 결과는 미확인. 오프라인 C++ 일정 2개, Python 분석 11개(합성 18-trial 포함) 통과. 합성 데이터는 실제 UE 실험 데이터가 아님.
