# AMR — 입력 기반 순차 차분 이동 복구 / PlayDemo

## 현행 사양 — v0.2.1 (2026-12-07)

**이 절이 아래 v0.1~v0.2의 역사적 실행 설명을 대체한다.** 제공된 v0.2 README의 유효한 내용을 여기 통합했다. 루트 README_AMR_PATCH.md는 필요하지 않다.

- 적용: Editor/Live Coding 종료, 프로젝트 백업, 증분 ZIP 덮어쓰기, Development Editor Win64 전체 빌드. Content/Config/맵 유지. `Lv_LocalRubberbandCompare`의 지면 충돌 컴포넌트 Mobility는 Static이어야 한다.
- `Ravs.PlayDemo`: AMR ON, 랜덤 OFF. F=1200ms, G=250ms, M=AMR 토글(복구 중 불가), C=카메라, R=랜덤, V=실좌표/TECHNICAL. dedicated server+client 1, single process PIE, fixed 60Hz, native history 18, time dilation off. 종료 시 설정 복원.
- 서버: 최근 180 입력, 양축 양자화+점프 flag 3 bytes/sample, 최대 540 bytes(프로토콜 제외), generation/sequence 포함 unreliable RPC. ACK 정체 및 회복 중 제한 전송. 동일 시간 슬롯에서 native baseline과 누락 입력의 평면 근사 차분을 순서대로 저장. 전체 입력/물리 rollback 아님. `FTeleportEffect` 미사용. Mover generated movement hook(` [AMR PIR] generated movement hook bound=1`)에서 현재 입력 55%, 과거 차분 45% 합성; 최대 정상 속력, 가속도, 충돌/지면 검사 유지. 다음 권위 프레임에서 실제 이동으로 Queue 정산. 입력이 없는 경우도 복구 예산은 45% 제한. 9초(540 frame) deadline, 새 gap/점프/비보행/동적 지면/콜백 누락/충돌 등에서 중단.
- 클라이언트: native 권위 갱신과 Display 상대 오차를 순차 반영. 동일 방향 감속 우선, 표시 최대 115%, 회복 최대 12초. Capsule 자체의 별도 재생, 과거 서버 이동 FIFO, 전투/동적 환경 복구 미구현. 안전 fallback에서 시각 점프 가능. 같은 시간의 모든 이동량 보존은 보장되지 않는다.
- 표시: 자홍 Server/녹색 Display 실제 좌표 및 3초 Trail(최대 30Hz). 서버 캐릭터는 로컬 포즈 복제 proxy. Yellow는 현재 입력 유지 가정의 최대 1.5초 예상 서버 경로(보행 보장 아님, 실행 직전 충돌 검사), cyan은 Display 0.35초 속도 투영. 노란 Capsule/Y 오프셋 없음. Display만 POP. 빨간 X=안전 실패.
- HUD: Debt settled=서버 상태 Applied(관측된 Queue 정산), Root sync=서버와 Client Root 거리 10cm 이내 0.25초 유지, Display sync=서버와 Display 중심 거리 동일 조건 유지. 손실 중 또는 100ms 초과 샘플 공백에서 지속 판정 리셋. 동기화는 같은 프로세스의 관측 좌표 비교이며 동일 simulation frame 검증이 아니다. Queue 미생성(NoChange/Idle) 및 거절은 debt 완료로 표시하지 않는다. 세 상태는 실제 이동 정책을 변경하지 않는다.
- 자동: 기존 `Ravs.RunTxTests` 54회 OFF, 신규 `Ravs.RunAmrTests` 108회 OFF/ON. [02 실행](02_Experiment_Guide.md), [03 검증](03_Experiment_Results.md). 현재 UE 빌드/PIE 미검증.

---

## 아래는 이전 버전 기록 (현행 아님)

2026-12-07 · GE_AIReplication UE 5.8 · **통합 데모 구현 후보, UE 빌드/PIE 미검증**.

## 목적
시각 완화(TX Recovery Stabilization)는 유지하고, 누락된 이동 의도를 서버에서 재계산하여 권위 Capsule 위치까지 복구한다. 클라이언트 Mesh 위치는 신뢰하지 않는다. 실제 Mover 전체 롤백이 아니라 정적 평지의 제한적 입력 재생과 차분 위치 반영이다.

## 적용 및 체감
1. 원본 프로젝트 백업. Editor와 Live Coding을 종료한다. 패치 ZIP의 `Source`, `Scripts`, `docs`를 기존 프로젝트 루트에 덮어쓴다. Content, Config, uproject, 기존 맵은 변경하지 않는다.
2. Development Editor / Win64 전체 C++ 빌드 후 Unreal Editor 실행. Output Log 명령 입력란에서 `Ravs.PlayDemo` 실행. 기존처럼 전용 서버+클라이언트 1명, single-process PIE, NP fixed 60Hz, native input send count 18, TX-only loss.
3. HUD `AMR ON | Ready for F/G` 확인, 클라이언트 창 포커스. 기본 AMR ON, 랜덤 주입 OFF. M은 현재 캐릭터/카메라를 유지한 채 비교 모드 전환. 손실/복구 중 입력은 무시된다. 주입 종료 후 최소 650ms 및 표시 복구 완료 조건을 만족해야 새 손실을 시작할 수 있다.

| 키 | 동작 |
|---|---|
| WASD | 직접 이동 |
| C | 기존 카메라 프리셋 순환 |
| F | TX 100% 손실 1,200ms |
| G | TX 100% 손실 250ms |
| M | AMR ON/OFF (OFF는 기존 시각 완화) |
| R | 기존 랜덤 TX 주입 ON/OFF |
| Esc / Stop PIE | PIE 종료, 네트워크 설정 복원 |

### 가장 먼저 할 비교 (넓은 평지, 카메라 방향 고정)
- M으로 AMR OFF 확인. W로 이동하다 F를 눌러 손실 주입 후 바로 D로 전환. 약 1.5~2초 D 유지 후 멈춘다. 녹색 Display가 실제 자홍 Server 위치로 얼마나 되돌아가는지 관찰한다.
- 같은 위치/방향으로 돌아가거나 PIE를 재시작한다. AMR ON에서 같은 조작을 반복한다. 통신 복구 때 노랑 Candidate, 자홍 Server, 빨강 Root, 녹색 Display 순서 및 HUD 결과를 확인한다.
- W→S 반전, W→정지, 정지→W도 같은 방식으로 비교한다. G(250ms)는 native input history만으로 gap이 없을 수 있다. 직선도 서버가 이미 hold-last로 이동했다면 차분이 0이어야 한다.
- 벽 앞 F, 손실 중 점프/낙하를 시도한다. 복구 거절 또는 기존 안전 fallback이 정상적인 결과일 수 있다. 정적 평지 외는 실험 대상이 아니다.

색상: Magenta=서버 실제 Capsule, Red=클라이언트 Root, Blue=Native, Green=Display, Yellow=검증을 통과하고 큐에 넣은 서버 목표(최대 4초, 고정된 과거 후보). Yellow는 서버의 현재 위치가 아니다. 이 색상/서버 좌표 읽기는 기존 single-process PIE의 진단 시각화만 사용하며 복구 데이터는 실제 owner RPC로 전달한다.

### HUD / Output Log
- `No new native sequence gap observed since last burst`: native 수신/소비 경로에서 새 gap 관측 전 또는 gap 없음. 작은 손실에서는 정상일 수 있다.
- `Waiting for history`: gap 확인, bounded history 대기.
- `No material correction / small gap`: 1~2개 누락이거나 차분 20cm 미만. 추가 위치 보정 없음.
- `Mover effect queued`: 검증된 목표를 Mover 큐에 등록했으나 실제 반영은 아직 확인되지 않음.
- `Authority moved (observed)`: 후속 서버 프레임에서 목표 근접 및 방향성 이동 관측. 작은 보정은 정상 이동과 관측상 구분이 완벽하지 않음. 정확한 effect callback/NP sync state 검증 아님.
- `Rejected: time / sequence window`, `input / jump`, `collision / ground`, `model / budget`: 불충분한 시간 슬롯, 입력 불일치/점프/비보행, 안전 위반, 모델 차이/시간 예산 초과. 서버 위치 강제 변경 없음.
- `Expired`: 30 서버 프레임 안에 anchor+gap+close를 포함한 history 미수신.
- `Mover application unconfirmed`: 큐 등록 후 최대 3 서버 프레임 내 위치 관측 실패. 효과가 실행되지 않았다는 단정도, 성공이라는 단정도 하지 않는다. 큐를 반복 등록하지 않는다.

HUD `missing`은 native sequence gap 수, `validated`는 안전 검사를 통과한 대체 슬롯 수(실제 native 입력 소비 ACK와 별개), `candidate delta`는 요청 보정 거리이며 적용 거리 또는 개선율이 아니다. `server window`는 gap anchor→close 간 서버 프레임 차이. `model error`는 baseline 근사와 현재 실제 Root 거리.

`Saved/Logs/GE_AIReplication.log` 또는 PIE Output Log에서 `[AMR]`와 `[AMR Demo]` 검색. generation, gapEnd, missing, replaced, windowFrames, unsimulatedSlots, correction, modelError, before, candidate, actual 기록. `[LRB Parity]`, `[TX]`와 컴파일 오류도 보존. 단일 데모 세션의 로그로 전달 가능. 기존 `Ravs.RunTxTests` 54회는 AMR OFF로 유지하여 기존 실험 기준선을 보존한다. AMR 전용 정량 자동 시험/동일 시작 위치 리셋은 후속 작업.

## 설계 / 파일
| 파일 | 변경 책임 |
|---|---|
| `MovementRecovery/TxAmrCore.h` | 엔진 독립 입력 패킹, 시간 슬롯 계획, 가감속 step |
| `MovementRecovery/TxAmrTypes.h` | RPC/결과 관련 자료형, 서버 ledger |
| `LocalRubberbandMoverPawn.Amr.cpp` | history 저장/전송, 검증, 재생, 권위 효과 등록 및 관측 |
| `LocalRubberbandMoverPawn.h/.cpp` | replication, fixed pre-sim hook, presentation 연계 |
| `LocalRubberbandComparisonSubsystem.h/.cpp` | 데모 설정, 수동 주입/비교 HUD/후보 표시 |
| `Tools/Tests/Movement/test_tx_amr_core.cpp` | 엔진 독립 C++ 테스트 |

- Client: 180 입력(명목 3초) 최근 이력, 3 bytes/sample(양축 8bit 양자화+점프 flag), first sequence+generation. 최대 540 bytes 입력 payload(UE RPC/프로토콜 오버헤드 제외). ACK 정체/Recovering 및 그 후 750ms 동안 100ms 간격 unreliable owner Server RPC로 반복 전송. 손실 주입 상태를 복구 로직이 직접 읽지 않는다. Native NP 설정 및 sequence ACK는 그대로 유지.
- Server: fixed `OnPreSimulationTick`에서 server frame, native sequence, 실제 위치/속도, 의도 및 Walking 상태를 기록. ledger 최대 210 슬롯. 재시뮬레이션 callback 제외. global server frame 번호가 실제로 건너뛰면 해당 슬롯을 미실행으로 기록하되 baseline 실제 위치와의 차이를 확인한다. 역순, wrap, 지나치게 긴 간격은 fail closed.
- 첫 fresh sequence gap에서 이전 anchor와 새 close를 잡는다. 3~96개 누락, 3개 이상의 관측된 대체 가능 슬롯, 최대 127 프레임 window, close 이후 최대 30프레임 tail. 마지막 N개의 반복/미실행 슬롯에만 누락 입력을 순서대로 넣는다. 관측 슬롯이 부족하면 최신 일부만 대체. 이미 소비된 fresh 입력은 대체하지 않으며, 뒤에 소비된 tail도 동일 시간에 재생한다. 미래 시뮬레이션 시간 추가 금지.
- RPC: owner 전송, generation 확인, length/seq 범위/lead/age/50ms 수신 rate/양자화 방향 크기 검사. anchor/close 및 batch에 포함된 fresh native 입력 대조. 거짓 클라이언트 입력의 진실성을 증명하지는 못한다. 실제 time/velocity/position/target은 서버에서 결정.
- Replay: native baseline과 counterfactual 모두 서버 anchor부터 동일 frame 시간으로 평면 가감속 근사(`TxRecovery::AdvanceVelocity`). Baseline의 실제 root 대비 model error가 35~100cm 범위의 허용치 초과 시 거절. `target = current authoritative root + (replay - baseline)`; 중복 이동 방지. 1.70s 대체 시간, 최대 1,000cm 및 2*speed*replacedTime+speed*.20 차분 한도. 점프/비보행/높이 변화/수직속도 거절. Replay 모든 step 및 최종 현재→target 경로와 한 step 진행 후의 예상 경로에 capsule sweep/overlap/평평한 static ground support 확인. 안전한 끝점만 확인하는 것이 아니라 경로도 검사. 현재 월드만 확인하며 과거 월드 상태는 없음.
- Commit: 서버의 Mover `QueueInstantMovementEffect(FTeleportEffect)`를 사용, 대상 위치 및 현재 회전 유지. Actor Tick SetActorLocation 없음. 한 번의 검증된 위치 효과이며 전체 Mover velocity/yaw/aux state rollback, 점프, 이동 플랫폼, combat event replay는 구현하지 않음. Native 입력 ACK를 가짜로 증가시키지 않음. 서버 sync 보정 및 적용 타이밍은 실제 PIE에서 반드시 검증해야 한다.
- Visual: 기존 Mesh/Camera 및 fallback 유지. 300ms 이상 ACK 정체 후 reconnect 시 최대 250ms 동안 서버 결과를 기다린 다음 남은 Native 오차만 기존 방식으로 보정. 안전 guard는 계속 적용. AMR OFF에서는 지연 추가 없음.
- AMR은 Editor PIE 비교 맵의 remote pawn에서만 명시적으로 켜짐. 새 generation으로 이전 RPC 무효화. 네트워크 fault injector는 복구의 입력이나 목표를 만들지 않음.

## 검증 (실행된 범위)
Linux g++ C++17 `-O2 -Wall -Wextra -Werror` 및 `-fsanitize=undefined,address` 테스트 통과.

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Werror Tools/Tests/Movement/test_tx_amr_core.cpp -o test_tx_amr_core
./test_tx_amr_core
```

합성 54슬롯 / 600cm/s / 2048cm/s² 예제: 동일 직진 hold 차분 0cm, 미실행 슬롯 직진 +540cm, 90도 회전 (-420.68, +420.68)cm, 반전 -738.4cm, 정지 -457.04cm. 실제 프로젝트 속력/충돌/PIE에서 측정한 값이 아니다. 패킷 검사, 전체/부분 슬롯 계획, 역순/범위 거절도 통과. UE 5.8은 환경에 없어 UHT/UBT, linker export, RPC 전달, PreSimulation callback 실제 시점, effect의 서버 적용/클라이언트 reconciliation, 실제 충돌 성능, 주관 체감은 검증하지 못했다. Epic 5.8 API 문서의 FMoverTimeStep, FTeleportEffect, UMoverComponent::QueueInstantMovementEffect 사용. 기존 MinimalAPI 때문에 특히 링크 확인 필요.

공식 API 참고:
- https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8
- https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Mover/FTeleportEffect?application_version=5.8
- https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Mover/FMoverTimeStep

## 후속
1. UE 빌드 및 수동 실험: OFF/ON 반전·90도 회전, 정상, 250ms, 1200ms, 벽, 점프. log status/실제 server root 비교.
2. 입력 frame mapping, baseline 모델 오차, Mover effect 적용 시점 및 authoritative sync state 검증. 정상 동작과 부작용 확인 후 Mover의 실제 walking model 재사용 및 velocity/rotation 상태 복구 연구.
3. AMR OFF/ON paired 54회 또는 108회, 정상 기준 상대 이동 손실/실제 권위 복구율/시각적 보정/충돌 및 CPU/추가 네트워크 비용 측정. 이전 54회 결과를 AMR 성능으로 간주하지 않음.
4. 복구 보안, 악성 RPC, 동적 월드, 서버 역사와 상호작용 판정의 제한을 별도로 연구한다.

## AMR v0.1.1 — Presentation / Safety Diagnostics

Reference: `게임공학_B수정.pptx`, slide 8, embedded 14 s clip. The demo now defaults to separated presentation. V cycles SIDE -> TECHNICAL -> OVERLAY -> SIDE. C retains the existing camera presets; F/G/M/R retain their prior meaning.

- SIDE: magenta server authority position, green local Display. The server's visual-only skeletal mesh uses the client's current pose (leader pose), not a measured dedicated-server animation pose. The server marker, mesh, trail and recovery diagnostics are translated by +150 cm along world Y for readability. This offset does not change positions used in measurements, physics, or validation; the apparent screen gap is not the physical separation.
- OVERLAY: same tracks at real coordinates; overlapping proxy mesh is hidden near the local model to avoid visual interference. TECHNICAL: restores all four ring/trail channels (Server, Root, Native, Display).
- Each track's speed is sampled at up to 30 Hz from unshifted horizontal positions and wall-clock time. A sampled speed above 1.5 times the pawn's configured maximum speed highlights the segment and holds POP! for 0.7 s. This is a demo diagnostic, not an engine-tick performance statistic. A server POP may indicate intentional recovery, not a visual rubber-band event.
- Yellow capsule (120% size), arrow, and status label persist until a subsequent injection/result or disabling AMR. Queued, observed and unconfirmed remain distinct. Red X marks the first safety-check failure at the reported point; exact reason is printed in HUD and `[AMR Safety]` log. This does not mean the client collided at that position.
- Safety acceptance rules are unchanged: floor Mobility, slope, overlap, capsule skin, horizontal sweep and ground sampling remain as in v0.1. No claim of fixing the previously observed rejection yet. This revision is intended to identify the rejecting condition before changing safety policy.
- Same-process PIE debug visualization only, no runtime gameplay replication or auto-suite changes. No real simultaneous AMR ON/OFF counterfactual; M switches between separate runs. Existing gameplay/camera logic is unchanged. UE 5.8 UHT/UBT/PIE and appearance not verified in this environment.

## AMR v0.1.2 — 실제 좌표 중심 시각화 (2026-12-07)

v0.1.1의 SIDE 시각화는 폐기한다. 아래가 현행 PlayDemo 표시 사양이다.

| 표시 | 의미 |
|---|---|
| 자홍 실선 및 링 | 서버 권위 Capsule 위치 샘플과 현재 발 위치 |
| 초록 실선 및 링 | 클라이언트 Display 위치 샘플과 현재 발 위치 |
| 노란 점선 및 화살표 | 서버가 검증한 순간 위치 보정 벡터 (Before → Candidate) |
| 빨간 X | 안전 검사 실패 위치 |
| POP! | Display 위치 샘플 속도가 설정 최대 속도의 1.5배를 초과 |

- 기본 ACTUAL POSITIONS. `V`로 TECHNICAL과 전환. 두 모드 모두 XY 표시 오프셋 0. 근접할 때 서버의 시각 전용 복제 모델만 숨겨 겹침을 줄이며, 실제 위치와 링은 유지한다. 서버 모델 포즈는 기존과 동일하게 로컬 포즈 복제다.
- 일반 Trail은 이전 3초(기본값), 최대 30Hz로 유지한다. 자홍 선 두께 7, 초록 일반 선 두께 3, 초록 POP 구간 두께 11. 서버 및 Root/Native에서 POP을 표시하지 않는다. 속도는 위치 차분값이며 서버 순간 보정도 포함할 수 있다.
- 목표 노란 Capsule은 제거한다. Before와 Candidate는 서버 Capsule 중심이므로 발 위치로 변환하고 바닥 가림 방지를 위해 Z만 8cm 올려 표시한다. `RECOVERY PLAN`은 큐에 들어간 보정, `LAST RECOVERY (observed)`는 후속 권위 프레임에서 목표 근접 관측, `LAST PLAN (unconfirmed)`는 실제 적용 미확인 상태다. 결과가 갱신되거나 다음 손실이 시작되면 이전 표시가 사라지며 AMR OFF에서는 그리지 않는다.
- 현재 권위 이동 복구는 FTeleportEffect 순간 위치 보정이다. 직선 화살표는 승인된 보정 방향과 크기이며 미래의 연속 보행 경로가 아니다. 서버의 샘플 Trail 역시 순간 보정 구간에서 실제로 모든 중간점을 통과했다는 의미가 아니다. 과거 입력 재생 경로 또는 클라이언트 예측 경로를 서버의 미래 이동으로 표시하지 않는다. 곡선 경로를 실제 추종하려면 별도의 이동 복구 알고리즘 변경이 필요하다.
- 안전성 검증은 변경하지 않는다. 앞서 `ground is not Static`이 나온 맵에서는 실제 지면 컴포넌트를 Static으로 설정해야 한다. 본 패치에는 Content 변경이 없어 수동 맵 수정이 유지된다.
- 확인: F 손실 중 방향 전환, 정상 시 링 근접 및 복제 모델 숨김, 손실 시 실제 거리만큼 분리, 승인 시 노란 선, 거절 시 빨간 X, M OFF 시 복구 표시 없음, V 기술 모드. C/F/G/M/R 조작 및 자동 실험 유지. 엔진 독립 테스트 통과, UHT/UBT/PIE 미실행.

## v0.2 — Progressive Input Recovery (PIR)

순간 위치 반영 대신 서버 권위 proposed movement에 현재 입력(55%)과 과거 차분 Queue(45%)를 합성하고 다음 프레임 실제 이동 관측으로 정산한다. 과거 동일 시간 슬롯 검증/모델 오차/Static 지면 검증은 유지한다. 클라이언트는 native 권위 갱신을 기준으로 Display 상대 오차를 순차 반영하며 동일 방향의 뒤처짐에는 감속 우선, 뒤에서 따라갈 때 표시 최대 115% 속력 허용. 모든 이동 보존은 보장하지 않는다. 별도 서버 과거 프레임 FIFO의 클라이언트 Capsule 재생은 미구현. 구체적인 초기 정책, 제한, 테스트 및 로그는 이 문서 상단의 현행 사양 참조.

시각화: 실제 좌표 유지, 자홍/초록 실측 위치 Trail, 노랑 현재 입력 고정 가정 1.5초 예상 서버 경로, 하늘색 Display 속도 투영. 예상 경로는 실행 직전 안전 검사로 변경/중단될 수 있다. `F/G`, `M`, `V`, `C`, `R` 그대로. 신규 HUD는 debt/segments/net settled/server gap net travel을 표시한다. `Progressive debt settled (observed)`는 큐 정산 완료이며 화면과 서버의 수렴 성공을 보장하지 않는다.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

이동 정책 및 시각화 유지. 미사용 복제 필드 제거, HUD 동기화 관측 추가 및 AMR 자동 실험 계측 도입. 과거 README 내용은 상단에 통합했다.

---

## v0.2.2 Checkpoint — 최신 실행 의미 (2026-12-07)

**이 변경 사항은 상단 v0.2.1의 M키/OFF 설명에 우선한다.** `Ravs.PlayDemo` M키는 Native(OFF)/전체 AMR(ON) 전환이다. OFF에서 독립 시각 완화와 서버 AMR을 모두 끄고 카메라는 Capsule 중심 추적. ON에서 원래 Display 카메라 오프셋과 복구 로직 유지. 기존 54/108회는 역사적 visual-only OFF 기준선 보존. 신규 `Ravs.RunAmrCheckpoint` 및 OBS 실행은 [08](08_AMR_Checkpoint_OBS.md) 참조. UE/OBS 실기 미검증.
