# RAVS v1.2 Interactive Demo

## 적용

RAVS v1 + v1.1 Auto Suite가 이미 적용된 GE_AIReplication (UE 5.8) 프로젝트용 덮어쓰기 패치입니다. 원본 프로젝트 및 기존 v1.1 파일을 백업하고, 에디터를 종료한 상태에서 ZIP의 `Source` 폴더를 프로젝트 루트에 덮어쓴 뒤 Development Editor / Win64 빌드를 진행합니다. 변경 파일은 `LocalRubberbandComparisonSubsystem.h/.cpp` 두 개뿐입니다. Pawn, RAVS Core, RAVS Component 및 기존 실험 계획 파일은 변경하지 않습니다.

## 실행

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

## HUD 및 로그

HUD: 실제 RAVS 모드, Visual Camera, 월드 delta 기반 FPS 추정, 선택 손실 및 현재 client NetDriver TX/RX, 남은 시간, 롤백 콜백 수, 수용한 보정 이벤트 수, 잔여 추정 벡터의 크기, 추가 오프셋 및 상한, 수평 visual-root gap, limit/deadline/blocked 현재 상태, 목표 수렴 시간. 롤백/이벤트/손실 카운트는 모드 변경 시 초기화됩니다. 순간 플래그는 한 프레임 표시일 수 있으므로 상세 판단은 CSV로 하세요. HUD의 `residual`은 Mover 움직임으로부터 추정한 보정량이며 서버의 정확한 예측 오차가 아닙니다. 월드 delta 기반 FPS 역시 렌더링 FPS의 정밀 측정값이 아닙니다.

`Saved/Experiments/LocalRubberbandRavsDemo/<GUID>/`

- `samples.csv`: 기존 위치/속도/카메라/롤백/RAVS 상태 스키마 유지. 같은 수동 세션에서 모드 전환 시 segment가 증가합니다.
- `mover_rollbacks.csv`: 기존 롤백 콜백 로그.
- `manual_controls.csv`: 상태 변경을 관찰한 샘플 시점, segment, RAVS 모드, auto loss, 선택 지속시간/방향, burst 상태/횟수, 실제 TX/RX 및 실효 설정. `samples.csv`의 time_s와 같은 시간 기준. 정확한 네트워크 패킷 타임스탬프가 아니라 프레임 단위 관찰 기록입니다.

수동 모드에서 CMC 또는 자동 실험으로 넘어가면 수동 로그를 닫습니다. 새 수동 모드 시작 시 새 GUID가 생성됩니다. 정상적인 PIE 종료 시 버퍼를 flush합니다. 장시간 로그를 쌓을 경우 저장 용량에 주의하세요. CSV 저장 오류는 HUD에 표시됩니다.

## 권장 체감 비교

1. 3(R0), Y로 TX 선택, U/I로 1200ms 설정, R 자동 손실 OFF 확인.
2. W로 직진하다 T를 누르고 바로 S로 반전. 손실 및 보정이 끝날 때까지 기다림.
3. 5(R6), 같은 위치/방향/손실로 반복. 마우스를 고정하고 같은 타이밍에 전환하면 비교에 유리합니다.
4. BOTH 500ms 및 TX 500ms 90도 전환도 각각 R0/R3/R6으로 비교. V를 켜면 실제 위치와 화면 위치가 어긋나는 정도를 확인할 수 있습니다.
5. 체감이 좋지 않은 상황은 모드, TX/RX/BOTH, 시간, 이동 방향, 벽/점프 여부를 기록하고 로그와 함께 전달하세요.

## 검증 및 한계

- 기존 v1.1 소스와 비교하여 핵심 자동 실험 함수 14개 및 Pawn/완화 코어/컴포넌트 파일의 동일성을 확인했습니다. 자동 실험 진입과 공유 세션 시작 로직은 수동 기능 격리를 위해 수정되었습니다.
- 수동 손실 선택, 기존 손실 정책, R0~R6 순환 계산의 실제 소스 표현식을 추출하여 독립 C++17 컴파일 및 테스트를 통과했습니다. `InteractiveDemoValidation.txt` 참고.
- 이 환경에는 Unreal Engine 5.8 UBT/UHT/Editor가 없습니다. 전체 프로젝트 빌드, 키 매핑, 카메라, 네트워크, HUD 및 로그 생성의 실제 PIE 동작은 미검증입니다. Blueprint 수정이나 RAVS v2 알고리즘 변경은 포함하지 않습니다. 벽/전투/점프의 안전성은 아직 별도 검증 대상입니다.
