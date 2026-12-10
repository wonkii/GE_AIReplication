# A+C 공통 CMC 및 실험 격리 — 통합 패치 1

2026-12-10 · 기준선: 업로드된 `AIReplication.zip` · UE 5.8

## 범위와 결정

- A: 이동 상태 동기화 (CMC). C: 관찰자 적응형 스무딩 (CMC). B: 조작자 RAVS/AMR (Mover).
- `URubberbandMovementComponent`의 기존 클래스명과 속성을 유지하고, 이를 `UObservedPlayerMovementComponent` 및 `USprintObservedMovement`의 기반으로 사용한다. A의 일반 SavedMove와 전용 SprintTrial PackedMove/SavedMove는 서로 독립적으로 유지한다. 기존 A/C의 자동 실험 명령과 맵은 유지한다.
- `ARubberbandCharacter`는 상위 캐릭터의 A-capable CMC를 사용한다. 수동 Sprint는 기본 Off로 두어 기존 C 입력을 보존한다. 필요하면 같은 프로세스 PIE에서 `Movement.Sprint MoveData` 또는 `SeparateRpc`로 활성화한다. 기존 BP의 직렬화된 기본 서브오브젝트 클래스 변경은 UE 에디터에서 반드시 검증해야 한다.
- `bObserverResearchEnabled`는 기본 false. C 연구 캐릭터 또는 명시적으로 선택한 A 연구용 관찰자에서만 사용한다. 원래 서버 이동 검증, 소유자 예측, 전투 판정 및 B의 Mover 소스는 변경하지 않았다.
- C의 `rb.*` 기록, 자동 종료, 카메라, 속도, 스무딩 등은 `Lv_Rubberband`로 한정한다. 캐릭터 대상도 `ARubberbandCharacter`로 한정한다. A 통합 모드는 별도 `rb.SprintTrials`를 사용하며 A의 SprintTrial 캐릭터에만 적용한다. 일반 플레이어/Enemy에는 C 실험 설정이 적용되지 않는다.
- `rb.Batch`/`rb.Plan`은 C 맵의 단일 프로세스 PIE에서만 실행한다. 수정하는 CVar의 원래 값과 설정 우선순위를 유지하고 모든 C PIE NetDriver의 원래 패킷 시뮬레이션을 저장한다. 완료/취소/월드 종료 시 원래 설정을 복원하고 메타데이터를 설정 복원 전에 닫는다. A/B의 월드는 대상이 아니다. 배치가 진행 중일 때 C의 다른 수동 명령을 실행하지 않는다. 배치 중 직접 CVar를 변경하지 않는다. 일반 수동 `rb.Run` 및 직접 입력한 CVar 값은 배치 트랜잭션의 대상이 아니다. 필요 시 CVar를 수동으로 초기화하거나 에디터를 재시작한다.
- 스무딩 원래 속성 및 예측 캐시 시간 복원, 중복/역순 Timestamp의 송신/수신 기준쌍 유지, 0.5초 초과 공백 후 지터/버퍼 재기준화. 5초 이상 역행은 새 epoch로 간주하는 휴리스틱이며 장시간 지연과 Timestamp reset 구별은 UE 실험 필요.
- 기존 C의 gain 6.0 기본값 및 실험 이름을 유지한다. A+C 선택 모드에서는 발표 Ada-T 파라미터 7.6, 0.010 s, 0.06–0.25 s, RateLimit OFF를 사용한다. 과거 측정과 혼합하지 않는다.
- `DefaultGame.ini`와 `PackageLan.ps1`에 누락 5개 맵의 Cook 항목을 추가했다. 맵 포함과 기능의 패키지 지원은 다르다. AMR은 여전히 PIE 실험 전용이며 A+C 모드도 PIE 전용이다. 기존 B 전용 맵/PlayDemo는 보존한다. 기본 시작 맵은 Lv_Jang 유지.

## Windows / UE 5.8 필수 확인

1. 기존 프로젝트는 별도 백업한다. ZIP을 새 폴더에 풀고 `.uproject`를 우클릭하여 Visual Studio 프로젝트를 생성한다. `GE_AIReplicationEditor Win64 Development` 클린 빌드를 먼저 진행한다. 기존 Binaries/Intermediate를 복사하지 않는다.
2. 에디터에서 `Content/ThirdPerson/Blueprints/BP_RubberbandCharacter`를 열어 Compile한다. CharacterMovement의 실제 클래스가 `UObservedPlayerMovementComponent`인지 확인한다. BP 클래스 불일치/컴파일 오류가 있으면 저장 전에 로그와 스크린샷을 남긴다. 기존 Blueprint 바이너리는 변경하지 않았다. 상속된 Rubberband 속성과 InputScript가 정상인지 확인한다.
3. Lv_Jang에서 Dedicated Server + 2 clients (Play As Client, Run Under One Process)를 실행한다. `rb.SprintTrials 0` 이후 기존 `SprintTrial.TapCompare 1` (12셀) 실행. 실패 시 원본 기준선과 로그 비교.
4. 별도 PIE에서 `rb.SprintTrials 1` 이후 `SprintTrial.TapCompare 1` 실행 (Exp 0.06). 다시 별도 PIE에서 `rb.SprintTrials 2` 이후 같은 명령 실행 (Ada-T). 모드 변경은 실험 시작 전에만 수행한다. Output Log `[A+C] ... observer mode=1/2`와 각 manifest의 `ObserverResearchMode`, `ConditionHash`를 확인한다. 실험을 마치면 `rb.SprintTrials 0`을 입력한다. 단일 프로세스 PIE를 사용한다. C 조건과 A의 패킷 조건은 동일하지 않으며 이 비교는 통합 기능 파일럿이지 관찰자 지터 전용 검증이 아니다. 별도의 owner/observer 네트워크 조건 요인 설계 및 동일 패킷 계측은 후속 작업이다.
5. Lv_Rubberband에서 Play As Client + 2 clients + Run Under One Process. `rb.Batch 1 J100-300 2,3t:g7.6 0.06`을 이동자 콘솔에 입력한다. 완료 후 `rb.Record`, `rb.Smooth.Mode`, `rb.Smooth.LocationTime`, `rb.Ada.Gain`, `rb.Ada.UseRate`, `rb.AutoScript`, `rb.AutoQuit` 값을 시작 전 값과 비교한다. 별도 실행에서 `rb.Batch.Stop` 및 PIE Stop으로 종료하여 복원되는지 확인한다. 미리 nonzero net emulation을 설정한 경우에도 원래 값으로 돌아와야 한다. C의 `rb.Record` 및 `rb.MoveSpeed`가 다른 맵에 적용되지 않는지 확인한다.
6. C 맵에서 수동 `Movement.Sprint MoveData` / `Movement.Sprint SeparateRpc` / `Movement.Sprint Off` 검증. 기존 `rb.Batch` 자동 스크립트와 동시에 하지 않는다.
7. B 확인: PIE 종료 후 Output Log `Ravs.PlayDemo`, M 키로 Native/AMR 전환, F로 TX 1.2s 손실. 기존 AMR 및 비교 맵 소스 변경 없음. 252회 정량 재실험, 부분 복구/정체 정책은 아직 후속 연구이다.
8. 패키징: `Scripts/PackageLan.ps1` 실행 후 로그에서 8개 Cook 대상 맵을 확인한다. 패키지 AMR 실행을 성공 기준으로 삼지 않는다.

## 컨테이너 검증

- `g++ -std=c++17 -O2 -Wall -Wextra -Werror`로 `test_observer_jitter.cpp`, `test_tx_amr_core.cpp`, `test_tx_amr_observation.cpp`, `test_tx_checkpoint_plan.cpp` 4종 실행: 통과.
- `PYTHONPATH=Scripts/Analysis:Scripts/Testing python -m unittest discover -s Scripts/Testing -p 'test_*.py' -v`: 9/9 통과. 합성 데이터와 스크립트 경로 테스트이며 Unreal/OBS 실행 아님.
- UE 5.8 Windows 빌드, UHT, PIE, Blueprint 재컴파일, Cook, 실제 네트워크 동작은 이 환경에서 실행할 수 없었다. 실제 통합 효과 수치도 아직 측정하지 않았다.
- 추후: A+C 정량 요인 실험 및 메타데이터 비교, B의 안전한 부분 복구 및 수렴 제어, 공통 CMC/Mover 전략 선정 후 A+B+C 동시 적용.
