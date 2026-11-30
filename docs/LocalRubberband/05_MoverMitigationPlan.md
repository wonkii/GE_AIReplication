# 5단계 연구 계획 — Mover Plugin을 참고한 로컬 러버밴딩 완화

## 연구 질문
서버 권위를 유지하면서 자신이 조종하는 캐릭터의 큰 위치 보정이 유발하는 역방향 이동, 화면 튐, 입력감 저하를 줄일 수 있는가? 기존 CMC 자동 기준선 및 수동 관찰 레벨을 보존하고 Mover의 설계와 구현을 조사한다. Mover가 러버밴딩을 완전히 해결한다는 전제는 두지 않는다.

## Mover 참고 범위 (UE 5.8)
Epic의 공식 문서에서 Mover는 롤백 네트워킹을 지원하는 모듈형 이동 시스템이며 실험적 플러그인이다. Network Prediction 또는 Chaos Networked Physics 백엔드를 사용할 수 있다. 첫 비교는 Network Prediction 백엔드로 한정하고 Chaos는 별도 후속 과제로 둔다.

1. 같은 시뮬레이션 프레임의 예측 상태와 권위 상태를 비교하고 재조정/롤백/재시뮬레이션하는 경로를 조사한다.
2. `EMoverSmoothingMode::VisualComponentOffset`는 이동 루트 자체가 아니라 시각 컴포넌트를 오프셋하는 방식이다. 고정 틱과 렌더 주기 차이에 대한 보간과 큰 재조정 직후의 보정 완화는 구분한다.
3. `IFixedSmoothingService`의 공개 API는 reconcile 이후 보정 스무딩을 향후 개선 대상으로 언급한다. 이것은 해당 서비스 문서의 설명이며 Mover 전체/Chaos 백엔드가 큰 보정을 처리하지 못한다는 결론은 아니다. 설치한 UE 버전의 소스와 직접 실행으로 확인한다.

## 조사 체크리스트
| 확인할 코드/기능 | 확인할 사항 |
|---|---|
| `UMoverComponent`, `EMoverSmoothingMode` | 시각 컴포넌트 등록, 스무딩된 상태 적용, Root/Visual 차이 |
| `FMoverDataStructBase::ShouldReconcile` 및 실제 SyncState 구현 | 위치·속도·이동 모드 불일치 조건, 비교하는 시뮬레이션 프레임 |
| Mover Network Prediction backend/liaison | 권위 상태 수신, rollback, resimulation, 최종 결과 적용 |
| `IFixedSmoothingService`, `NetworkPredictionService_Smooth.inl` | 고정 틱 스무딩 및 reconcile 전후의 표시 위치 연속성 |
| Mover Examples / `L_CharacterMovementBasics`, `AnimatedMannyPawn` | 실제 이동 입력·시각 상태·네트워크 PIE 구성 |

파일/함수명은 공개 API 및 탐색 출발점이다. 설치된 엔진의 `Engine/Plugins/Experimental/Mover/` README와 소스에서 정확한 위치·이벤트·호출 순서를 확인한 뒤 커스텀 지점을 정한다. 서버 보정 이벤트 전후 Root, Visual, Camera 및 시뮬레이션 Frame을 기록한다. CMC의 replay ID와 Mover frame ID를 같은 개념으로 강제하지 않는다.

Mover 비교는 별도의 브랜치 또는 복제 프로젝트와 신규 맵에서 시작한다. Plugins에서 Mover 및 Mover Examples 활성화, Network Prediction의 Preferred Ticking Policy=Fixed, Simulated Proxy Network LOD=Interpolated, Enable Fixed Tick Smoothing=True를 샘플 문서에 따라 확인한다. 설정은 실제 기록에 명시하고 CMC 기준선을 변경하지 않는다. 기존 ACharacter/CMC를 Mover Pawn으로 바로 바꿀 수 있다고 가정하지 않는다. 이번 배포에서는 `.uproject` 및 Config를 수정하거나 플러그인을 활성화하지 않았다.

## 가설 및 실험군
| 그룹 | 방식 | 목적 |
|---|---|---|
| C0 | 기존 CMC | 자동 기준선 및 수동 체감 |
| C1 | CMC + 고정 시간 시각 오프셋 감소 | 보편적 비교군 |
| C2 | CMC + 입력 방향/속도 기반 시각 보정 | 자체 가설 검증 |
| M0 | Mover 기본 설정 | 기본 시스템 비교 |
| M1 | Mover + 방향/속도 기반 시각 보정 | Mover 내부 추가 효과 검증 |

H1: 고정 시간 보간은 즉시 보정보다 프레임간 튐을 줄이지만 Visual–Root 괴리가 늘 수 있다.

H2: 이동 방향 및 오차 크기를 고려해 화면상 가속/감속을 조절하면 일반적인 보간보다 입력 반대 방향 이동을 줄일 수 있다. 단, 정지, 벽 충돌, 큰 오차에서 모든 역방향 이동 제거를 보장하지 않는다.

H3: Mover의 롤백/시각 스무딩 구조에서 큰 재조정 이후의 시각적 오프셋을 별도로 다루면 기본 Mover 대비 개선될 수 있다. Mover가 이미 동일 기능을 제공하는지 확인하고 중복 스무딩을 피한다.

### 제안 알고리즘과 서버 권위
초기 사용자 제안은 (1) 서버가 최대 허용 속도로 클라이언트 위치에 접근, (2) 클라이언트가 서버 방향으로 움직일 때 가속, (3) 반대 방향일 때 감속하는 양방향 수렴이었다. 그러나 최대 속도 제한만으로 이동의 정당성은 보장되지 않는다. 첫 구현은 **서버 추격을 하지 않고**, 정상 재조정 결과 Root/Capsule과 이전 표시 위치 사이의 오프셋만 줄이는 방향으로 한다. 실제 충돌 위치·공격/피격·입력 전송·서버 이동 계산은 변경하지 않는다. 서버 추격 정책은 검증된 입력과 경로, 이미 처리한 입력의 중복 방지 등 별도 보안 검증이 가능한 경우에만 독립 실험으로 고려한다.

시각적 오프셋 E = P_visual - P_root. 보정 시 기존 표시 위치를 가능한 한 유지한 뒤 오프셋 감소 속도를 조절한다. 정상 이동이 +X이고 표시 위치가 Root보다 앞서 있을 때는 표시 이동 속도를 감소시켜 Root가 따라오도록 한다. 이동이 서버 방향이면 가속을 고려하되, 가속도/오프셋 크기/보정 시간 상한을 적용한다. 수직 이동과 정지, 벽, 점프, 넉백, 순간이동은 별도 정책. 이동 방향과 오프셋 내적은 후보이며 최적의 함수와 파라미터는 아직 확정하지 않는다. 목표 수렴이 불가능하거나 괴리가 안전 상한을 넘으면 빠른 보정 또는 즉시 보정으로 전환한다. 카메라 위치만 별도로 스무딩할 경우 회전 입력 반응성과 충돌 처리를 별도로 검증한다.

## 실험 순서와 측정
1. [수동 레벨](04_ManualLab.md)에서 큰 오차의 실제 튐과 조작감 확인, 로그/영상 확보.
2. 동일 시작 위치·이동 패턴·네트워크 조건의 CMC 기준선 자동 반복. 기존 7조건 및 B500/B1000/B2000 스트레스 조건을 분리. 합성 주입은 별도 집계한다.
3. Mover 샘플에서 Network Prediction 기본 보정 경로 계측, 동일 조건에 가까운 신규 Mover 맵 구성. 이동속도/가속도/충돌 형상/카메라/FPS/Tick 조건을 맞추고 맞출 수 없는 차이는 보고한다.
4. C1/C2, M1을 독립 구현해 비교한다. 순차적으로 기능을 추가하고 동일한 권위 보정 이벤트/입력 재생 비교로 알고리즘의 효과를 분리한다.
5. 평지 직진/정지/반전에서 시작하고 점프, 벽, 반복 교정, 전투는 이후 검증한다. 실제 시뮬레이션 오차의 크기는 replay/rollback 이후 현재 상태 변화로 별도 측정한다.

| 평가 지표 | 의미 |
|---|---|
| 역방향 이동 거리 및 시간 | 입력 방향에 반하는 실제 Visual 이동 성분 (입력 방향과 유효한 프레임 계측 추가 필요) |
| 최대 프레임간 Visual/Camera 이동, acceleration/jerk | 체감 튐. 정상 이동·시점 변화와 구분 |
| 보정 수렴 시간 | 오프셋이 정한 허용 오차 이내로 유지될 때까지 |
| 최대 및 누적 Visual–Root Gap | 표시와 로컬 판정 위치의 괴리 |
| 정상 속도 대비 편차 및 지속 시간 | 속도 변화로 인한 조작감 저하 |
| 권위 상태/충돌/공격 판정 | 완화 과정에서 서버 판정 일관성이 변경되지 않았는지 검증 |
| 사용자 평가 | 무작위 순서, 방식 이름을 숨긴 비교로 체감 불편함·조작감 조사 |

현 Recorder의 샘플은 실제 렌더 프레임과 동일하지 않다. 입력 방향과 정확한 보정 수렴 측정, 보정 완료까지의 가변 분석 구간은 후속 계측으로 추가한다. 수치 기준(오차 상한, 속도 보정률, 시간 제한)은 기준선 로그/플레이 평가를 기반으로 사전 확정한다. 연구 가설은 검증 전이며 개선을 보장하지 않는다.

## 공식 참고 자료
- [Mover in Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/mover-in-unreal-engine?application_version=5.8)
- [무버 샘플](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/mover-examples-in-unreal-engine?application_version=5.8)
- [UMoverComponent](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8)
- [EMoverSmoothingMode](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/EMoverSmoothingMode?application_version=5.8)
- [IFixedSmoothingService](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/NetworkPrediction/IFixedSmoothingService?application_version=5.8)
- [FMoverDataStructBase::ShouldReconcile](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FMoverDataStructBase/ShouldReconcile?application_version=5.8)

검증 범위: UE 5.8 공개 문서 및 제공된 프로젝트 소스 확인. 실제 엔진 내부 코드 전체, Mover 설정 적용, PIE, 정량 결과, 보안/판정 검증은 미수행이다.
