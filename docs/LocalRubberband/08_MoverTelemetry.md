# CMC / Mover 실시간 관찰 및 소스 분석 (UE 5.8)

## 목적

`Lv_LocalRubberbandCompare`에서 1(기본 CMC), 2(기존 0.45초 시각 보정), 3(실제 Mover + Network Prediction)을 그대로 사용한다. 이번 변경은 **관찰 도구**이며 이동, 네트워크 장애, 보정 정책 자체를 변경하지 않는다. 서버 위치를 추격시키거나 클라이언트 위치를 신뢰하지 않는다.

## 적용

1. 기존 ABC v2 및 Setup Fix 적용 상태에서 PIE와 에디터를 종료한다.
2. 이 패치를 프로젝트 루트에 덮어쓴다. `GE_AIReplication.uproject`는 변경하지 않는다. 기존 `Mover`, `MoverExamples`, `NetworkPrediction` 플러그인 활성화 상태를 유지한다. `GE_AIReplication.Build.cs`에 Mover 모듈 의존성이 추가되므로 직접 변경한 Build.cs가 있다면 `PublicDependencyModuleNames`의 `"Mover"`만 병합한다.
3. Development Editor x64로 빌드하고 에디터를 재실행한다. 기존 비교 레벨을 열고 Play As Client / Number of Players 1 / Run Under One Process ON / 별도 Network Emulation OFF로 실행한다. 레벨 재생성은 필요 없다.
4. 1/2/3 모드 선택, WASD 이동. R로 자동 손실 ON/OFF, V로 위치 마커 표시 ON/OFF (기본 ON). 기록은 자동 시작하며 PIE 종료 시 마지막 버퍼를 저장한다.

## HUD / 마커

- 초록: 동일 프로세스 내 실제 Dedicated Server의 현재 이동 루트 위치. PlayerId와 Pawn 클래스가 일치할 때만 표시. 서버 데이터는 네트워크로 전송받은 스냅샷이 아니라 읽기 전용 관찰이다.
- 노랑: 클라이언트 이동 루트. CMC는 캐릭터 루트, Mover는 GetUpdatedComponent 결과.
- 청록: 시각적 기준점(이동 루트 + 기본 Mesh/Visual 배치 오프셋을 제거한 현재 표시 오프셋). Mesh 원점 그 자체가 아니다. 정상적인 수직 Mesh 배치가 큰 보정으로 잘못 집계되지 않도록 처리한다. 구성/애니메이션에 따른 오프셋도 포함될 수 있다.
- reported: CMC Velocity 또는 Mover GetVelocity의 수평 크기. root/visual/camera: 연속 world post-actor-tick 위치 샘플의 XY 이동 거리 / 실제 경과 초. 렌더링 픽셀 속도가 아니며 카메라 회전/lag도 포함할 수 있다. 카메라는 PlayerCameraManager의 조회 시점 캐시이다.
- Visual offset: 시각 컴포넌트의 세계 위치와 루트의 기본 시각 배치 위치 차이의 3D 크기. 모든 값 cm 또는 cm/s.
- Server-now gap: 서버 현재 위치와 클라이언트 현재 위치 차이. 두 시뮬레이션 프레임은 일치하지 않을 수 있으므로 **Prediction Error가 아니다**. 단순 지연 자체도 포함된다.
- CMC callbacks: 현재 관찰 구간의 OnClientCorrectionReceived 호출 수. 이전 HUD에는 Pawn 누적값도 남아 있다. Last shift는 입력 재실행 후 마지막 완료된 위치 이동(콜백 순간의 서버 위치 차이 아님); 새 콜백과 같은 프레임에 아직 갱신되지 않을 수 있다.
- Mover rollbacks: 실제 OnPostSimulationRollback 호출 수. 바인딩 이후 현재 구간에서 집계하고, 마지막 무효화된 프레임 → 복원 프레임을 표시한다. Bursts는 네트워크 장애 주입 횟수이며 rollback이나 correction 수가 아니다. 서로 다른 이벤트를 횟수만으로 동일하게 비교하지 않는다.
- NA: 해당 모드에 맞지 않거나 값을 읽지 못했거나 샘플 간격이 유효하지 않은 값. 0은 관찰값이다. 데이터 조회는 엔진의 공개 Blueprint 함수만 호출하고 반환 타입을 확인한다.

## CSV

`Saved/Experiments/LocalRubberbandCompare/<GUID>/samples.csv` 및 `mover_rollbacks.csv`. Output Log에 실제 세션 폴더 출력. 초당 한 번 버퍼를 추가 기록하고 PIE 정상 종료 시 flush. 비정상 종료 시 끝부분이 유실될 수 있다. 기존 자동/수동 실험 폴더는 변경하지 않는다.

samples.csv는 경과 시간(단조 시계), segment, mode, 장애 상태/횟수, 샘플 간격, root/visual/camera/server의 XYZ 위치, 보고 속도와 각 샘플 수평 속도, 시각 오프셋, 현재 서버 위치 괴리, CMC 콜백/마지막 replay shift, Mover rollback 누적 수를 기록한다. 모드 변경이나 Pawn 변경 시 새 segment를 시작하고 첫 위치 차분을 NA로 처리한다. 250ms 이상의 샘플 간격도 차분에서 제외한다. 동일 프레임의 예측 오차, 정확한 보정 수렴 시간, 리샘플된 jerk는 이번에 구현하지 않는다. Mover callback 기록은 관찰 시작 이후의 것만 담는다.

mover_rollbacks.csv는 실제 이벤트 발생 시간, segment, 구간 내 순번, 복원할 서버 프레임(to_server_frame), 무효화된 서버 프레임(from_server_frame)을 담는다. 프레임 차이는 무효화된 범위의 단서이지 실제 재시뮬레이션 횟수나 위치 보정 거리와 동일하지 않다.

## 첫 비교

1. 1번 모드에서 평지 직진/급정지/방향 전환을 20~30초 반복. R은 ON. 장애 직후 콜백 증가 및 root/visual/camera 속도 변화 확인.
2. 2번으로 바꾸고 비슷한 움직임을 반복. reported 속도는 유지되는데 visual 속도가 감소하는지, Visual offset이 감소하는지 관찰.
3. 3번으로 전환하고 동일한 움직임 반복. 롤백 이벤트 발생 여부 및 화면 위치 변화 확인. 이벤트가 없다면 장애 주입만 발생한 것이므로 보정 완화가 성공했다고 결론내리지 않는다.
4. PIE 종료 후 CSV를 비교. 각 segment의 첫 샘플, Pawn 전환을 제외한다. 기본 이동 속도/카메라/애니메이션이 서로 달라 아직 엄밀한 성능 비교는 아니다.

## Mover 코드 분석 경로 (공개 API 기반, 설치된 엔진 원본에서 추가 검증)

엔진 루트 `Engine/Plugins/Experimental/Mover/Source/Mover/`:
- `Public/MoverDataModelTypes.h` 및 해당 cpp: sync state와 ShouldReconcile 경로(실제 비교 허용치 및 필드 확인).
- `Public/Backends/MoverNetworkPredictionLiaison.h` 및 해당 cpp: Network Prediction과 Mover 연결, 상태 복원/시뮬레이션/최종화 호출 순서.
- `Public/MoverComponent.h` 및 해당 cpp: OnSimulationRollback, OnPostSimulationRollback, GetUpdatedComponent, GetPrimaryVisualComponent, GetBaseVisualComponentTransform, SmoothingMode, 스무딩된 상태의 적용 경로.
- `Public/Debug/MoverDebugComponent.h` 및 해당 cpp: 엔진 내장 이동 이력과 롤백 디버그의 동작.
- `Engine/Plugins/Runtime/NetworkPrediction/Source/NetworkPrediction/Public/Services/NetworkPredictionService_Smooth.inl`: 고정 tick 사이의 보간과 재조정 이후 큰 위치 차이의 스무딩을 분리해서 조사. 공개 IFixedSmoothingService 설명은 재조정 이후 보정 스무딩을 향후 개선으로 언급한다. 이것만으로 5.8의 모든 Mover 백엔드에 큰 위치 보정 스무딩이 없다고 결론내릴 수 없다.

공식 자료:
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverDebugComponent
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FMoverTimeStep
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/NetworkPrediction/IFixedSmoothingService

## 검증 및 제한

실제 UE 5.8 소스 전체/바이너리에 접근할 수 없는 환경에서 작성했다. 공개 API의 rollback delegate, FMoverTimeStep.ServerFrame, Mover getter, World post-actor-tick 이벤트를 확인했으며 실제 UHT/C++ 빌드와 PIE는 미검증. Mover가 MinimalAPI이므로 getter는 공개 Blueprint UFunction을 통한 읽기 전용 조회로 처리한다. UE 빌드에서 delegate 시그니처가 다른 경우 설치 엔진의 MoverComponent.h를 기준으로 확인해야 한다. Mover 의존성을 게임 모듈에 추가하지만 실험 동작은 WITH_EDITOR && DO_ENABLE_NET_TEST 및 PIE 비교 맵 클라이언트로 제한한다. 서버와 클라이언트가 한 프로세스에서 실행하는 전용 실험 도구이지 출시 게임의 보정 로직이 아니다. 기록 및 디버그 드로잉의 성능 영향도 향후 계측해야 한다.
