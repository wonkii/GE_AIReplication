# 실제 Mover 비교 레벨 (UE 5.8)

## 목적

`Lv_LocalRubberbandCompare` 한 레벨에서 **1 = 기본 CMC, 2 = 기존 자체 완화 CMC, 3 = 실제 Mover + Network Prediction** 을 직접 조작하며 비교한다. Mover를 흉내 내는 알고리즘을 추가하는 것이 아니라 Epic의 Mover Examples `AnimatedMannyPawn` Blueprint를 로드해 서버에서 생성/빙의한다. 기존 CMC 맵, 6~9 수동 기록과 자동 실험은 그대로 둔다. 이 패치는 `AIReplication_QuickMitigation_AB_Patch.zip`까지 적용한 상태가 전제다.

## 최초 한 번 설정

1. PIE 종료 후 에디터를 닫고 패치를 프로젝트 루트에 덮어쓴다. `GE_AIReplication.uproject`를 덮어쓰지 않는다.
2. 일반 Python이 설치되어 있다면 프로젝트 루트 PowerShell에서 `py Scripts/LocalRubberband/EnableMoverComparison.py` 실행. 기존 .uproject의 다른 설정을 유지하며 Mover, MoverExamples, NetworkPrediction을 활성화하고 최초 백업을 만든다. 또는 에디터 Edit → Plugins에서 Mover, Mover Examples를 켜고 재시작한다 (Network Prediction 의존성도 활성화 확인).
3. Development Editor x64 빌드 후 에디터를 시작한다. Project Settings → Network Prediction에서 Epic의 샘플 권장 설정을 적용한다: Preferred Ticking Policy = Fixed, Simulated Proxy Network LOD = Interpolated, Enable Fixed Tick Smoothing = true. 카오스 물리 백엔드는 사용하지 않으므로 Async Physics는 따로 켜지 않는다. 설정은 프로젝트 전체의 Network Prediction에 영향을 주므로 기존 값이 중요하면 기록한다.
4. Save All → File → Execute Python Script → `Scripts/LocalRubberband/SetupMoverComparison.py`. `/Game/SCB/LocalRubberband/Lv_LocalRubberbandCompare`가 생성된다. 이미 있으면 덮어쓰지 않고 열기만 한다. 에디터에서 생성 실패 시 기존 `Lv_LocalRubberbandManual`을 Save Current Level As로 위 이름에 복제하고 World Settings → GameMode Override = `BP_LocalRubberbandGameMode`를 확인한다.
5. 기존 PIE 설정 유지: Number of Players 1, Net Mode Play As Client, Run Under One Process ON, Enable Network Emulation OFF. 새 비교 맵에서 Play.

## 조작

- WASD, 마우스, Space: 기존 이동 및 샘플 Pawn의 조작.
- `1`: CMC 기본 보정. `2`: CMC 자체 시각 스무딩 (수평 최대 200 cm, 0.45초). 같은 CMC Pawn에서 바로 변경한다.
- `3`: 실제 Mover `AnimatedMannyPawn` (Network Prediction). CMC와 다른 Pawn을 서버가 PlayerStart 근처에서 생성 및 Possess하므로 잠깐의 전환과 위치 초기화가 있다. 1/2로 돌아갈 때도 마찬가지다. 전환 순간의 이동은 러버밴딩으로 세지 않는다.
- `R`: 자동 네트워크 장애 ON/OFF. 기본 ON. 별도 기록이나 콘솔 명령 필요 없음.
- 5초 정상 구간이 지난 뒤 WASD 이동 입력이 있는 경우, 클라이언트 NetDriver 양방향 100% 패킷 손실을 1.2초 적용하고 원래 설정 복원. 각 모드에 동일한 조건 사용. 모드 변경/PIE 종료/비활성화 시 복원. 모드 전환 후 5초 대기. 네트워크 에뮬레이션을 PIE에서 별도로 켜지 않는 것을 권장한다.
- 이전 수동 맵의 150cm 서버 위치 강제 이동은 새 맵에서는 사용하지 않는다. Mover의 동기화 상태를 무시하고 서버 Actor 위치를 덮어쓰면 공정하지 않기 때문이다.

## 화면 표시 및 해석

`1 CMC BASELINE` / `2 CMC MITIGATION` / `3 MOVER / NETWORK PREDICTION`이 실제 현재 Pawn 기준으로 표시된다. MoverComponent와 Network Prediction Liaison이 존재하지 않으면 `BACKEND NOT VERIFIED`로 표시하고 자동 장애를 중지한다. `NETWORK LOSS 100% BOTH` 동안 직진 또는 방향 전환하고, `NETWORK RESTORED TO PIE SETTINGS` 직후의 움직임을 비교한다. `Bursts`는 장애 주입 횟수이지 러버밴딩 횟수가 아니다. CMC에서만 `CMC callbacks (pawn total)`, `Last shift`, `Offset`을 표시한다. Mover rollback 수는 아직 계측하지 않는다. 패킷 손실이 항상 위치 보정을 발생시키는 것은 아니다. Mover가 부드럽다는 결론을 내리기 전에 같은 움직임을 반복하고 실제 보정 여부를 별도 검증해야 한다.

## 문제 해결

- Mover 전환 실패: Content Browser의 Settings → Show Plugin Content/Show Engine Content 활성화 후 `/MoverExamples/Pawns/AnimatedMannyPawn` 확인. 플러그인 설치 경로/버전에서 샘플 이름이 달라지면 스크립트의 MOVER 및 C++ `MoverClassPath`를 일치시킨다. 에디터에서 공식 `L_CharacterMovementBasics`의 기본 Pawn이 정상 조작되는지도 먼저 확인 가능하다.
- Mover는 샘플 Pawn의 입력 매핑 초기화를 그대로 사용한다. 전환 시 CMC 컨텍스트를 제거하고 CMC 복귀 시 캡처한 컨텍스트를 복원한다. Mover에서 키 입력이 작동하지 않으면 `No active input contexts` 표시 및 샘플 Blueprint의 Input Mapping Contexts Applied / PawnClientRestart / Enhanced Input 초기화 확인. 공식 샘플 자체는 동작하지만 비교 레벨에서 입력이 동작하지 않는 경우, 샘플의 PlayerController 의존성을 확인할 필요가 있다. 현재 설치 환경에서 검증하지 못한 항목이다.
- `BACKEND NOT VERIFIED`: MoverComponent의 Backend Class가 `MoverNetworkPredictionLiaisonComponent`인지, Pawn 복제가 활성화되어 있는지 확인. Chaos/Standalone 샘플로 대체하지 않는다.
- CMC 모드에서 러버밴딩이 발생하지 않으면 방향 전환/급정지를 섞어 반복한다. 기존 `Lv_LocalRubberbandManual`에서 강제 보정 데모는 계속 사용 가능하다.
- 원래 네트워크 설정 복원은 NetDriver가 유효한 동안 수행된다. 종료 시 Driver 자체가 파괴되면 다음 PIE는 새 Driver를 사용한다.

## 범위/보안

플레이어 입력 및 위치 판정은 원래 서버 권위를 유지한다. 새 비교 도구는 WITH_EDITOR && DO_ENABLE_NET_TEST와 PIE 레벨 이름/NetMode로 제한한다. 별도의 이동 RPC나 서버의 클라이언트 위치 추격을 추가하지 않는다. 같은 프로세스 안의 Dedicated Server에서 PlayerId에 일치하는 Controller만 서버가 정한 PlayerStart로 교체한다. 샘플 Pawn과 CMC의 속도, 카메라, 애니메이션, 물리 설정이 완전히 동일하지 않으므로 현재는 체감 데모이며 엄밀한 알고리즘 평가 실험은 아니다.

## 공식 참고

- https://dev.epicgames.com/documentation/ko-kr/unreal-engine/mover-examples-in-unreal-engine (AnimatedMannyPawn 및 Fixed/Interpolated/Smoothing 설정)
- https://dev.epicgames.com/documentation/en-us/unreal-engine/comparing-mover-and-character-movement-component-in-unreal-engine
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverNetworkPredictionLiaisonCo-
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/EnhancedInput/UEnhancedPlayerInput/GetAppliedInputContextData

## 검증 범위

이 패치는 소스/설정/레벨 생성 스크립트를 제공한다. UE 5.8 설치가 없는 환경에서 C++ 빌드, 실제 `.umap` 생성, Pawn possession, 샘플 입력 매핑 및 시각적 개선은 검증하지 못했다. Mover의 기본 스무딩을 사용하며 새 Mover 완화 알고리즘이나 rollback 계측을 구현한 것은 아니다.
