# RAVS v1 — 로컬 러버밴딩 완화 연구

## 상태
- UE 5.8 `AIReplication.zip` 기반 프로젝트 변경 초안. 엔진 소스 수정 없음.
- 엔진 독립 C++17 코어 컴파일 및 합성 테스트 통과. 기존 로그 18회 재생, 6개 모드 108회, R5 파라미터 81개 × 18회(1,458회) 평가 완료.
- 이 환경에 UE Editor/UBT가 없으므로 Unreal C++ 빌드, PIE 및 실제 카메라/충돌 결과는 미검증. 먼저 컴파일 및 소규모 G 비교를 확인해야 한다. 아래 수치는 실시간 게임 성능이 아닌 로그 재생 결과다.

## 설계
`Capsule -> NativeVisualAnchor -> MitigationVisualAnchor -> Mesh -> CameraBoom (visual follow)`.
Mover는 NativeVisualAnchor만 제어하고, RAVS는 로컬 Autonomous Proxy에서 후처리 XY 오프셋만 변경한다. Root/collision/replication/input prediction은 직접 수정하지 않는다. SpringArm의 기존 충돌 테스트는 유지한다. 제공 NP 소스에서 보간 finalize는 world pre-actor 단계에서 수행되며 RAVS는 PrePhysics tick, CameraBoom은 RAVS tick prerequisite를 갖는다. 실제 프레임 순서는 PIE에서 확인해야 한다.

- 롤백 delegate로 최근 120ms 보정 허용 창 생성. 실제 보정량이 직접 제공되지 않아 native 위치 차분에서 전/현 속도 사다리꼴 적분을 빼서 residual 추정. 임계값은 max(12cm, 기대 이동량 × 1.25). 롤백 콜백 자체를 위치 보정으로 간주하지 않는다.
- 감쇠 오프셋: 잔여 오프셋 - 새 residual, 목표 시간 0.10~0.45s (기본), 반대 방향이면 최대 35% 증가, 시간 배율/최대 .55s 제한. 95% 목표의 지수 감쇠, 가속도 제한은 일반 감쇠 단계에서만 적용.
- 추가 오프셋 최대 180cm, 총 수평 gap 목표 220cm. Native gap이 더 크면 기존 gap을 악화시키지 않는 정책이지 총 gap 절대 상한이 아니다. Deadline .65s 및 연속 rollback quiet gate; hard clamp, collision, deadline 시 급격한 변화가 남을 수 있다. 가속도/속도 제한은 전체 출력의 하드 보장이 아니다.
- 전체 모드에서 capsule 중심에서 목표 수평 위치까지 sphere sweep(반경 capsule × .8), blocked 시 추가 오프셋 제거. Mesh clipping을 완전히 방지하지 않으며, native offset 자체와 물리 충돌은 고치지 않는다. 별도 회전/수직/카메라 독립 필터는 구현하지 않았다. 일반 카메라 회전/조작 반응을 유지하기 위한 설계 선택이다.
- 실험용 pawn만 수정. Mover의 PrimaryVisualComponent를 일반 SceneComponent로 변경했기 때문에 native montage 및 mesh-specific API 의존성이 있는 본 게임에는 그대로 적용하지 않는다. 현재 실험 pawn은 single-node locomotion blendspace를 사용한다. G로 R0 parity 확인 필요.

## 모드
| 모드 | 동작 |
|---|---|
| R0 | native smoothing + visual camera, 추가 필터 없음 |
| R1 | 고정 150ms 지수 감쇠, 새 보정마다 교체 |
| R2 | magnitude-adaptive |
| R3 | R2 + 잔여 오프셋 누적, episode deadline |
| R4 | R3 + 이동 방향 인지 |
| R5 | R4 + correction rate 완화 + presentation collision sweep |
| R6 | R5 + 튜닝 후보: timeScale 1.25, accel 24000 cm/s² (기본 cvar 기준) |

## 오프라인 검증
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

## 실제 PIE 실험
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

## 세부 조정 CVar (시험 시작 전 설정, 매 pawn Configure에서 snapshot)
```
ravs.Threshold 12
ravs.MaxOffset 180
ravs.MaxGap 220
ravs.TimeScale 1
ravs.Deadline 0.65
ravs.Accel 12000
```
R6은 TimeScale ×1.25, Accel ×2. 기본값을 바꾸면 R5/R6 모두 영향 받으므로 첫 전체 run은 기본값 사용. 81개 탐색은 offline에서만 진행됨. 실제 PIE 확인 후 threshold, cap, timeScale, acceleration을 순차적으로 조정하고 반복 검증할 것.
