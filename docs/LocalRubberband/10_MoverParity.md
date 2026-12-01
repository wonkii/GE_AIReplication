# CMC / Mover 비교 조건 통일 (초기 구현)

## 목표
이전 Trials의 500 vs 800 cm/s 및 카메라/입력 차이를 제거하기 위해, `AnimatedMannyPawn`을 직접 소환하는 대신 `ALocalRubberbandMoverPawn`을 사용한다. Mover의 Network Prediction backend 및 기본 Walking/Falling을 사용하며 CMC 서버 권위나 기존 0.45초 완화 정책은 변경하지 않는다.

## 적용
- 최신 AutoObservation v2 적용 프로젝트의 루트에 이 패치를 덮어쓴다. 에디터 종료 후 Development Editor x64 빌드 후 재실행. Mover 및 Network Prediction 플러그인은 활성 상태를 유지한다. Mover Examples는 더 이상 이 비교 Pawn에 필요한 에셋이 아니지만 기존 프로젝트 설정은 변경하지 않는다.
- 기존 `Lv_LocalRubberbandCompare` 사용. 레벨 재생성 불필요. Play As Client / 1 player / Run Under One Process / Network Emulation OFF.
- R로 수동 자동 장애를 끄고 1, 2, 3에서 직접 조작을 비교한다. 3은 native Pawn으로 교체. 시작 위치에서 다시 생성된다.
- **N**: 세 모드 각 20초, 장애 없이 W 2초 / S 2초 / 정지 1초를 4회 반복. 클라이언트/서버 NetDriver packet simulation을 기본값으로 설정하고 종료 시 원래 설정을 복구한다. PIE 네트워크 에뮬레이션은 OFF로 유지할 것. N 또는 O 재입력으로 취소.
- **O**: 기존 장애 시험 (각 20초, 1.2초 양방향 손실 3회). N 결과를 먼저 검증한다.
- V: 위치 마커 표시. 기존 CSV 및 롤백 계측 유지.

## 맞춘 항목과 남은 차이
기준은 실제 `BP_LocalRubberbandCharacter_Clean`의 CDO(클래스 기본값)이다. 기존 Blueprint를 수정하지 않는다. Mover는 같은 Capsule 크기/프로필, Mesh 및 material, Mesh 상대 transform, SpringArm 길이/오프셋/회전/lag/충돌, Camera FOV/transform, Enhanced Input 액션을 읽는다. 같은 CMC context를 복원하고 동일한 yaw 기반 월드 방향 변환을 사용한다. 자동 실험의 카메라 yaw는 PlayerStart yaw로 고정한다. W/S 키 주입과 입력 일정은 그대로 유지한다. 실제 이동은 Mover가 수행하며 위치를 강제로 변경하지 않는다.

공통 설정은 MaxSpeed=MaxWalkSpeed(기존 관측 500), Acceleration=MaxAcceleration, Deceleration=BrakingDecelerationWalking, GroundFriction, BrakingFriction, BrakingFrictionFactor, separate braking flag, TurningRate=RotationRate.Yaw, JumpUpwardsSpeed=JumpZVelocity, MaxStepHeight, MaxWalkSlopeCosine이다. 런타임 CDO와 실측이 다르면 확인 필요. `[LRB Parity]` 로그에 설정과 준비 여부를 남긴다. Mover의 SmoothingMode는 VisualComponentOffset으로 지정하고 PrimaryVisualComponent는 Mesh로 지정한다. 이는 큰 보정 스무딩 보장과는 다르다.

ABP_PlayerCombat 에셋 문자열과 설명에서 ACharacter/CharacterMovementComponent 캐스팅이 확인되므로 Mover에 동일 ABP를 그대로 붙이지 않는다. 동일 프로젝트 `BS_Idle_Walk_Run`을 단일 노드 재생하고 시뮬레이션 속도 및 방향으로 구동한다. 기존 CMC ABP의 IK, 점프/착지, Root Motion, combat 및 state machine은 재현하지 않는다. 평지 걷기/달리기 비교가 우선이며 CMC와 Mover의 내부 회전, 마찰, air control, 카메라 tick 순서, 실제 애니메이션 및 물리 이동은 여전히 다를 수 있다.

## 결과
N 결과는 `Saved/Experiments/LocalRubberbandCompareClean/<GUID>/`. O 결과는 기존 `LocalRubberbandCompareAuto` 경로. `samples.csv`에 시작 yaw, root yaw, camera yaw/pitch가 추가된다. 기존 `auto_events.csv`, `mover_rollbacks.csv` 유지. 새 N 결과에 아래 분석을 실행할 수 있다.

```
python Scripts/Analysis/check_mover_auto_run.py "<GUID folder>"
python Scripts/Analysis/analyze_mover_clean.py "<GUID folder>"
```

정상 전진 속도(steady 구간 median), 90% 속도 도달 시간, 반전 시간(월드 투영 signed position velocity), 정지 시간(5 cm/s 이하), 정지 구간 순변위, 횡방향 편차, 카메라와 루트의 거리 비교를 출력한다. 반복 4개는 동일 trial 내 cycle이지 독립 run이 아니다. 임시 연구 목표: 정상 속도 5% 이내, 정지/반전 시간 차이 0.1초 이내, 고정 시점 카메라 거리 차이 5 cm 이내를 검토(합격 기준 확정 아님). 육안 및 실제 곡선을 함께 검토하고 파라미터를 조정한 뒤 O 재측정.

## 검증 상태
공개 UE 5.8 API와 기존 소스/에셋을 확인했고, 오프라인 일정/CSV 분석 테스트만 수행했다. UE 빌드, 네이티브 Pawn 생성, Mover 초기화, 애니메이션, 입력, 서버/클라이언트 설정 동일성, N 실측은 미검증. `MinimalAPI` 내보내기 문제나 새 Pawn의 설정 준비 오류가 있으면 Output Log를 확인해야 한다. 레벨 및 기존 자동 실험 코드/에셋의 구조는 유지한다.

공식 API 참고: https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UCharacterMoverComponent?application_version=5.8 ; https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UCommonLegacyMovementSettings?application_version=5.8 ; https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FCharacterDefaultInputs?application_version=5.8
