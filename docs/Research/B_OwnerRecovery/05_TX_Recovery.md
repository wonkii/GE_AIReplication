# 단일 TX Loss 완화 — 현재 구현 (2026-12-07)

> **현행 역할:** AMR OFF 시각 완화 기준선의 사양 및 과거 기록. AMR ON의 서버 차분 Queue/Display 조절은 [07_AMR_PlayDemo.md](07_AMR_PlayDemo.md)의 v0.2.1 현행 절을 참조한다. 아래 v0.1 위치 효과는 폐기된 역사적 방식이다. 현재 랜덤 주입은 기본 OFF, F/G 수동 주입, M 전환, R 랜덤, V 기술 표시 전환이다.

현재 기준: TX Recovery Stabilization + Camera Follow Hotfix + 통합 정리. 예전 R0~R15/RAVS 비교 모드는 사용하지 않는다. 상세 이력은 [01](01_Development_History.md), 실행은 [02](02_Experiment_Guide.md), 실측은 [03](03_Experiment_Results.md), 다음 작업은 [04](04_Research_Roadmap.md). 이전 Cleanup 시점의 사양은 [보관본](../../Archive/Ravs/TX_Cleanup_20261207.md).

## 목적과 한계
- TX(클라이언트→서버) 손실 중에도 표시 캐릭터의 입력 반응과 이동을 유지하고, 복구 때 잔여 오차를 완화한다. RX는 차단하지 않는다. 단일 시스템이며 서버 권위 및 Mover의 Root/충돌/Rollback은 유지한다.
- Display는 평면 입력·가감속 근사이며 실제 판정 위치가 아니다. 서버는 기존 Network Prediction/Mover 입력만 소비한다. 독립 Display의 경로 전체 사후 승인, 장기 손실 입력 전체 복구, 과거 판정 재계산, 서비스용 보안 검증은 구현되지 않았다.

## 구성
| 파일/계층 | 책임 |
|---|---|
| `LocalRubberbandMoverPawn.*` | 입력, ACK 기록, Mover 연결, 표시 이동, Mesh 및 카메라 |
| `TxInputSequence.h` | 네이티브 입력에 번호 추가 |
| `TxRecoveryState.h` | ACK 정체/복구 상태, 평면 속도 및 복구 step 계산 |
| `LocalRubberbandComparisonSubsystem.*` | Editor 전용 데모/손실 주입, Trail/HUD, 자동 실험/CSV |
| `TxTestPlan.h` | 54회 계획 및 Worker 분할 |
| `LocalRubberbandCharacter.*`, `LocalRubberbandMovementComponent.h`, `LocalRubberbandInputScriptComponent.*` | 기존 Blueprint/직렬화 호환용; 구 실험 실행 없음 |
| `GE_AIReplication.cpp` | Editor Worker 자동 시작 등록(기존 전투 시각화 유지) |

Root(Capsule) → NativeVisualAnchor → MitigationVisualAnchor(Display) → Mesh. CameraFollowAnchor도 Display의 자식이며, CameraBoom → FollowCamera를 연결한다. 기준 Mesh 오프셋을 역변환하여 카메라 중심 높이를 유지한다. 카메라 회전/스케일은 Display에서 상속하지 않고 기존 Capsule/controller 정책을 유지한다. SpringArm은 Pawn Tick 이후 PostPhysics에서 갱신하며 기존 충돌 검사/lag 설정을 유지한다. 별도 CalcCamera 위치 보정은 제거되었다. C키 프리셋 700/1100/1700cm, 수직에서 17.5°, FOV 65°.

## 실제 동작/설정
- Normal: Native를 그대로 표시. Waiting: ACK 진행 정체 40ms 또는 16ms 이상 정체 + Native 이동량 > 1cm + 1.35×최대속력×dt(유효 dt ≤50ms)에서 독립 표시 이동. 실제 손실 시작 시점과는 다르며 주입 플래그를 사용하지 않는다. 첫 유효 ACK 전에 손실 감지하지 않는다.
- Recovering: 16ms 이상에 걸친 ACK 증가 2회 이상을 관찰. 입력 기반 이동과 Native 오차 보정 병행. 추가 보정 60~500cm/s, 전체 수평 step 최대속력+400cm/s; 위치 1cm/방향 2° 이내 등에서 Native 복귀. 안전 fallback은 즉시 복귀할 수 있으므로 상한을 항상 보장하지 않는다.
- 안전: Root/이전 표시 후보에서 capsule sweep, 지면 및 경사 검사, 기준 위치와 10m 이격 제한, 점프/수직속도/프레임 dt/시간(Waiting 2초, Recovering 3초) 제한. 실패하면 Native로 돌아가며 같은 손실 중 반복 독립 이동을 막는다. 실제 서버 충돌 승인과 구분한다.
- 데모 실행 중 NP fixed 60Hz, smoothing 활성화, FixedTickInputSendCount=18(명목상 300ms), MaximumRemoteInputFaultLimit=2, np.TimeDilation.Enable=0. 종료 시 원래 값 복원. 프로젝트 기본 Config의 6개 입력 설정은 그대로이며 데모/실험이 임시 재정의한다. 입력 이력 개수 증가의 정상 통신 backlog 부작용이 실측되었다.
- 데모는 이동 중 3~7초 간격 판단, 70% 확률로 100/250/500/1000/1200/1500ms TX 100% 손실을 주입한다. Normal phase에서만 새 손실을 시작한다. HUD의 빨간 TX Loss는 주입 상태, 청록 TX Normal은 주입 종료 상태이며 Normal/Local prediction/Recovering/Safety fallback은 표시 상태다. Trail: 자홍 Server, 빨강 Root, 파랑 Native, 초록 Display. Ghost/Trail 유지.

## 확인 상태
최신 실제 54회 실험은 Stabilization 기준으로 18 BASELINE_OK, 25 PASS_TARGETS, 11 CHECK. Camera Follow Hotfix 이후 별도 카메라 좌표 실측 및 UE 전체 빌드는 제공되지 않았다. 이번 정리는 이동 로직과 판정 기준을 변경하지 않았다. 현재 실측 결과를 최종 카메라 수정 버전의 새 측정으로 간주하지 않는다.


---

## AMR v0.1 추가 (2026-12-07)

위 내용은 AMR OFF에서 유지되는 기존 TX 시각 완화 기준선이다. 최신 `Ravs.PlayDemo`는 AMR ON/랜덤 OFF, 수동 F/G/M/R 조작 및 Yellow 서버 검증 후보를 추가했다. 서버에서 180개 입력 이력을 별도 RPC로 받아 제한된 서버 프레임 슬롯 안의 누락 입력을 재계산하고 Mover 위치 효과를 요청한다. 전체 native rollback/velocity/전투 복구는 미구현이고 UE 빌드 및 실제 적용은 미검증이다. 기존 시각 완화/카메라 및 54회 자동 기준선은 유지. [07_AMR_PlayDemo](07_AMR_PlayDemo.md) 참조.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

기존 TX 기준선 및 이동/카메라 알고리즘 유지. `Ravs.RunTxTests` 54회 AMR OFF 및 기존 CSV/분석기 유지. AMR ON은 Mover generated movement에서 순차 차분 속도 적용(순간이동 아님). 별도 `Ravs.RunAmrTests` 108회 OFF/ON 비교 추가. [07](07_AMR_PlayDemo.md), [02](02_Experiment_Guide.md) 참조.

---

## 2026-12-07 — Native 비교 기준선 추가

기존 TX 시각 완화 알고리즘/54회 및 108회 실험 경로는 유지. 새 Checkpoint 및 PlayDemo에서는 OFF가 native visual/camera 경로이며 독립 시각 완화 및 서버 AMR 비활성. 공통 NP 설정·진단 marker/ACK는 유지. [08](08_AMR_Checkpoint_OBS.md) 기준.
