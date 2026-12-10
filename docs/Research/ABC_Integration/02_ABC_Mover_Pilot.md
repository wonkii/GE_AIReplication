# A+B+C 공통 Mover 통합 파일럿 — 통합 패치 2

2026-12-10 · 기준선 `AIReplication_AC_Integration_v1.zip` · UE 5.8 · PIE 전용 개발 후보

## 1. 목표와 범위

A(이동 상태 동기화), B(RAVS 및 AMR), C(관찰자 적응형 스무딩)의 개념을 동일 Pawn에 적용해 동시에 검증할 수 있는 실험 환경을 추가한다. B는 고정 60Hz Network Prediction 슬롯, 네이티브 입력 이력 및 서버 이동 훅에 의존하므로 Mover를 선택했다. 기존 A/C의 CMC 실험과 `Ravs.PlayDemo`, AMR 자동 실험은 삭제하거나 재설계하지 않는다. 기존 B의 실제 이동 복구 승인·충돌 검사·채무 스케줄러는 변경하지 않는다. 공통 Mover에서 A/C는 **이식한 파일럿**이며 원본 CMC 구현과 동일하다고 주장하지 않는다.

| 계층 | 통합 경로 | 권한 |
|---|---|---|
| A | Shift 상태 + 방향 입력 크기를 동일 Mover InputCmd에 반복 기록 | 소유자가 입력 생산, 서버가 네이티브 입력 실행 |
| B | 기존 Mover NP 및 RAVS/AMR, 60Hz, 18개 네이티브 이력 | 서버 검증 및 실제 이동, 소유자만 별도 Display 보정 |
| C | 별도 서버 진단 샘플 간격으로 지터를 추정하고 NativeVisualAnchor의 평면 표시를 필터링 | Simulated Proxy의 Mesh 표시만 변경 |

## 2. 구현 세부 사항

### A: 입력과 상태의 동시 전달

- `ABCWalkInput.h`의 `FABCWalkInput`은 기존 `FTxInputSequence`와 동일한 Mover 커스텀 데이터 구조 패턴을 사용한다. ABC 모드에서만 매 InputCmd에 걷기 요청 1비트를 추가한다. 기존 시퀀스 구조 및 AMR 3바이트 이력 형식은 유지한다.
- Shift를 누르면 최대 방향 입력 크기를 `350/650`로 축소하며, 놓으면 다음 InputCmd부터 정상 입력 크기로 복원한다. 정지 중에도 상태 비트는 전달한다. 실제 이동은 `FCharacterDefaultInputs`의 `DirectionalIntent`를 통해 수행된다. UE Mover 5.8은 이 입력을 방향과 세기의 의도로 정의한다. 참조: https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/EMoveInputType?application_version=5.8
- Mover의 `Settings->MaxSpeed`는 기존 비교 맵의 CMC 참조값을 유지한다. 따라서 350/650은 **비율**이며 절대 속도 350/650 cm/s를 강제하지 않는다. 예컨대 최대속도가 500이면 걷기 목표 크기는 약 269 cm/s이다. 가속도·마찰 및 B 복구 중 실제 속도는 달라질 수 있다.
- `ObserveABCInput()`은 서버의 fresh sequence에서 읽은 상태·입력 크기를 진단용으로 저장한다. 걷기 비트는 상태 확인용이고 서버 속력 상한을 변경하거나 별도의 가변 속력 정책을 강제하지 않는다. 따라서 원래 CMC A의 SavedMove/PackedMove 직렬화 또는 SeparateRPC 대조군을 그대로 이식한 것은 아니다. 별도 RPC 대비 효과 및 클라이언트가 허위 상태 비트를 제공하는 경우의 게임 정책은 검증/구현 범위 밖이다.
- B의 `RecordAmrInput()`에는 실제 네이티브 입력에 사용한 동일한 축소 방향 입력을 전달한다. 이력을 복구할 때도 동일한 평면 의도 및 서버 최대속력 상한을 사용한다. 상태 비트를 과거 이력에 별도로 추가하지 않으며, 점프 등 기존 AMR 거부 조건은 유지한다.

### B: 기존 실제 이동 복구 보존

- `LocalRubberbandMoverPawn.Amr.cpp`, `TxAmrCore.h`, `TxRecoveryState.h`, 기존 체크포인트 계획·실험 분석은 변경하지 않았다. `M`은 기존과 동일하게 Native Mover ↔ RAVS+AMR 비교를 의미한다. RAVS와 AMR 개별 토글은 아니다.
- 새로운 `ABC.PlayDemo`가 활성화되었을 때에만 Mover Pawn 생성 직후 서버에서 `bABCIntegration`을 켠다. 소유자가 해당 값의 복제를 받은 후 실험을 준비한다. 기본 `Ravs.PlayDemo` 및 자동 실험은 한 클라이언트로 실행하며 ABC 상태·샘플 변경 및 걷기 입력 추가를 하지 않는다. 단, 공통 Pawn에 새 replicated property 두 개가 추가되어 초기 복제 레이아웃은 바뀌므로 네트워크 바이트 단위 기준선이 완전히 같다고 간주하지 않는다.
- 부분 복구 허용, 동적 정체 제어, 252회 새 정량 실험 및 패키지 AMR 지원은 이번 범위가 아니다.

### C: Mover 전용 관찰자 파일럿

- 서버에서 약 50ms 이상 간격으로 `FABCObserverSample`(서버 발행 시각, 최신 native sequence, 걷기 요청, 입력 크기)을 복제한다. 위치 자체는 보내지 않는다. 이 property의 `OnRep` 시각과 발행 시각 차이로 기존 `ObserverJitter::Update()`를 사용한다. **원시 NP 패킷이나 CMC의 SmoothCorrection 도착 시각이 아니라 별도 진단 샘플의 도착 지터 추정치**이다. 복제 병합, 틱 간격, 지연 및 네트워크 상태의 영향을 받는다. 추가 네트워크 비용이 있고, 실험 성능에 대한 영향은 미측정이다.
- 원래 C의 `tau=clamp(0.06+7.6*max(0,J-0.010),0.06,0.25)` 파라미터를 재사용한다. Native Mover의 VisualComponentOffset에 대해 `Alpha=1-exp(-dt/tau)`의 추가 평면 저역통과 필터를 사용한다. CMC의 보정 시점 오프셋 감쇠와 달리 계속 움직이는 동안에도 지연이 생길 수 있다. 정량 결과를 C의 기존 -38%와 동일하게 취급하지 않는다.
- 관찰자 Native/Fixed/Ada-T pilot 모드는 `0/1/2`. 위치 필터는 WorldPostActorTick에서 실행되어 기록도 표시 적용 후 수행한다. XY 오프셋을 120cm로 제한하고, 250cm 초과 Native 이동 및 0.1초 초과 프레임 간격은 즉시 재기준화한다. 진단 샘플 0.5초 초과 공백 또는 기존 B 표시 충돌/지면 검사 실패 시 Native로 복귀한다. Z, 회전, Capsule, 서버 권위 이동 및 소유자 카메라를 변경하지 않는다. 복귀 프레임은 튈 수 있다. 원래 B의 지면 검사 사용으로 경사/공중/장애물 상황에서는 자주 fallback할 수 있다.
- NativeVisualAnchor는 파랑 구, 실제 Display는 초록 구로 표시한다. 관찰자는 고정 로컬 카메라를 사용하며 O로 중심을 다시 맞춘다. 관찰자 기본 CMC Pawn은 별도 충돌 장애물이 되지 않도록 서버에서 unpossess/destroy하며 관찰자 컨트롤러는 유지한다. PIE 종료 시 월드가 카메라 및 Pawn을 정리한다. UE에서 unpossessed observer의 view target과 원격 Mover relevance가 유지되는지 확인해야 한다.

## 3. 실행

1. ZIP을 별도 폴더에 풀고 `GE_AIReplicationEditor Win64 Development` 클린 빌드 및 UHT를 진행한다. 이전 v1의 CMC Blueprint 검증도 여전히 필요하다. Binaries/Intermediate를 이전 버전에서 복사하지 않는다.
2. PIE 종료 후 에디터 Output Log에서 `ABC.PlayDemo`를 입력한다. `Lv_LocalRubberbandCompare`, Dedicated Server, 두 클라이언트, 단일 프로세스 PIE, 고정 60Hz NP, 입력 이력 18개를 기존 데모 설정으로 시작한다. 두 클라이언트 중 먼저 유효한 조작자 Pawn을 갖춘 월드가 OWNER이다(창 번호를 고정하지 않는다). 다른 창은 OBSERVER이다. `[ABC] OWNER` / `[ABC] OBSERVER` 로그로 식별한다. 글로벌 GEngine 상태 메시지는 두 창에 함께 보일 수 있으며 실제 관찰자 카메라와 파랑/초록 표시로 구분한다.
3. `observer ready` 및 `Ready for F/G`를 확인한다. 관찰자 시작 실패 시 기존 Watchdog가 60초 내 중단한다. 두 창을 모두 확인하고 처음에는 정상망으로 테스트한다.

| 창 | 키 | 동작 |
|---|---|---|
| OWNER | WASD | 기존 이동 |
| OWNER | Shift(누름/놓음) | A 걷기/달리기 요청 |
| OWNER | M | Native / RAVS+AMR |
| OWNER | F / G | TX 1,200 / 250ms 손실 |
| OWNER | R / C / V | 랜덤 TX / 카메라 / 표시 변경 |
| OBSERVER | J | 해당 클라이언트의 수신 지연 100–300ms ON/OFF |
| OBSERVER | K | Ada-T pilot → Native → Fixed → Ada-T pilot (순환) |
| OBSERVER | O | 고정 카메라 다시 중심 맞춤 |

초기 A 활성, B 활성 요청, C Ada-T pilot, RX 지터 OFF. AMR 실제 활성화와 hook 사용 가능 여부는 기존 로그/상태로 확인한다. C가 실제 적용된 프레임은 `filter active`와 CSV `observer_filter_applied`를 확인한다. J는 observer의 NetDriver 설정만 바꾸고 F/G는 owner의 NetDriver 송신 손실만 바꾼다. 각각 원래 설정을 저장하고 OFF/종료 시 복원한다. 다른 맵이나 PIE 세션에서 전역 NetEmulation 명령을 동시에 쓰지 않는다.

### 권장 수동 확인 순서

1. 정상망: OWNER에서 WASD+Shift, Shift를 놓았다가 다시 누른다. `server echo` 상태가 따라오는지, 이동 중과 정지 중 모두 요청이 기록되는지 확인한다. 실제 속력 비율은 평지 정상 이동에서 측정한다.
2. B OFF: 정지 및 수렴 상태에서 M, F/G로 TX 손실 후 Shift 상태를 변경한다. 다음 native 입력 도착 후 서버 상태가 반영되는지 확인한다. B ON에서도 동일 조건을 반복한다. AMR이 안전 거부하거나 native NP가 이미 입력을 처리한 경우는 실패/NoChange 등으로 구분한다.
3. OBSERVER에서 J ON, K로 Native, Fixed, Ada-T pilot을 비교한다. 조작자가 동일 직선/정지/방향전환 동작을 반복한다. 파랑/초록과 J/tau, 실제 적용 상태를 확인한다. 고정 카메라 범위 밖이면 O를 누른다. K 전환 순간은 비교에서 제외한다.
4. 통합: C Ada-T pilot + J ON + B ON 상태에서 A Shift 변환과 F TX 1.2초 손실을 함께 실행한다. 소유자/서버/관찰자의 역할과 결과를 따로 기록한다. 자동 정량 실험이 아니라 수동 파일럿이다.
5. PIE 종료 후 `Saved/ABCIntegration/<session GUID>/owner.csv`, `observer.csv`를 확인한다. 기존 `Ravs.PlayDemo`가 다시 1클라이언트로 실행되는지, 원래 A/C 자동 실험이 별도 맵에서 동작하는지 확인한다.

## 4. 기록 정의와 한계

CSV는 각 창의 post-actor tick에서 동일 프로세스 `FPlatformTime::Seconds()` 기준으로 수집하며, `-1`은 해당 역할에서 측정하지 않거나 유효하지 않음을 의미한다. `authority_available=0`이면 authority root (0,0)는 무효 값이다. owner CSV의 authority 항목은 같은 프로세스 서버 Pawn을 읽는 진단 전용이며 알고리즘에 전달하지 않는다. `server_walk`/`server_seq`는 해당 클라이언트가 실제 받은 서버 샘플이며, `authority_walk`는 서버의 마지막 발행 샘플이다(실제 적용 순간의 정밀 타임스탬프가 아님). `authority_amr_status`는 ETxAmrStatus 정수(0 Idle, 1 AwaitingHistory, 2 NoChange, 3 Queued, 4 Applied, 5 RejectedWindow, 6 RejectedInput, 7 RejectedSafety, 8 RejectedModel, 9 Expired, 10 ApplyUnconfirmed)이다. `authority_remaining_cm`은 기존 AMR 결과의 남은 복구량 진단값이다. root는 캡슐 중심, native/display는 시각 앵커 위치이며 표시 mesh의 기준 오프셋이 포함된다. 따라서 원점 위치를 그대로 빼기 전에 메쉬 기준 오프셋을 확인한다. `display_speed_cm_s`는 유효한 연속 평면 표시 좌표 차분 속도이며 서버 이동 속도가 아니다. tau는 설정값, `observer_filter_applied`가 실제 적용 여부이다.

CSV는 정상 PIE 종료 시 저장하며 창당 120,000행까지만 메모리에 누적한다. 에디터 비정상 종료 시 저장을 보장하지 않는다. 두 CSV의 timestamp는 동일 프로세스에서도 정확히 일치하지 않으므로 시간 정렬 또는 가까운 샘플 매칭이 필요하다. 현재는 각 모드에 대해 동일한 수신 패킷을 재사용하지 않으므로 정량 효과를 직접 비교하거나 A/B/C 개선치를 합산하지 않는다. 새 통합 8개 조건/자동 반복 등 정량 설계는 별도 단계이다.

## 5. 검증 및 미검증

- `g++ -std=c++17 -O2 -Wall -Wextra -Werror` 독립 테스트 5종 통과(`test_abc_integration`, observer jitter, AMR core, observation, checkpoint plan). 걷기 비율/AMR 이력 양자화 호환, 서버 예산 상한 모델, 필터 파라미터·수렴·거리 제한·native reset 검사. **UE 네트워크 직렬화, Mover 물리, 실제 입력 동기화, 관찰자 표시 검증은 아니다.**
- 기존 Python 분석/실험 테스트 9/9 통과. CSV 스키마 정적 검사: 32 열. 실제 새 CSV 파일은 UE에서 생성해야 한다.
- UE 5.8, Windows 컴파일, UHT, PIE, Blueprint/패키징은 실행 불가. 특히 커스텀 Mover data struct의 serialization, 두 클라이언트 시작/관찰자 unpossess, 네트워크 시뮬레이션 분리, 기존 1클라이언트 자동실험 회귀 검증은 필수다.
- 기존 CMC A/C, B AMR 핵심 구현, Content와 Config는 유지했다. **완료된 최종 제품 통합이 아니라 동일 Pawn에서 3개 개념을 연결한 통합 실행 후보**이다. 전투/Root Motion/Enemy/일반 게임맵의 기능을 Mover로 이식하지 않았으며 실서비스 권위/보안 정책 검증도 하지 않았다.
