# Source — 엔진 코드

모듈명, reflected 타입명, Target 및 에셋 참조를 유지한다. 메인 게임 모듈의 외부 C++ 헤더 소비자가 확인되지 않아 `GE_AIReplication/Private/`에 구현과 내부 헤더를 함께 둔다. Public은 외부 모듈이 실제로 소비하는 헤더에만 사용한다.

| 경로 | 책임 |
|---|---|
| [Gameplay/Framework](GE_AIReplication/Private/Gameplay/Framework/) | 기본 캐릭터, 컨트롤러, GameMode 등 |
| [Gameplay/Combat](GE_AIReplication/Private/Gameplay/Combat/) | 전투, 피격, 환경 충돌, Root Motion 관련 기능 |
| [Research/StateSync](GE_AIReplication/Private/Research/StateSync/) | A 입력 상태 직렬화, 진단·실험 |
| [Research/OwnerRecovery](GE_AIReplication/Private/Research/OwnerRecovery/) | B Mover Pawn, AMR, RAVS, 실험 |
| [Research/ObserverSmoothing](GE_AIReplication/Private/Research/ObserverSmoothing/) | C CMC 스무딩, 지터 추정 및 실험 |
| [Research/Integration](GE_AIReplication/Private/Research/Integration/) | ABC Mover 입력/표시 계산 |
| [Research/SharpMovement](GE_AIReplication/Private/Research/SharpMovement/) | Enemy 이동 검출·복제·예측·기록 |
| [Templates](GE_AIReplication/Private/Templates/) | 기존 템플릿 변형 (삭제하지 않음) |
| [AIReplicationCore](AIReplicationCore/) / [AIReplicationNet](AIReplicationNet/) | 공용 detector / 네트워크 모듈 |
| [GEAnimationAnalysisEditor](GEAnimationAnalysisEditor/) | 에디터 애니메이션 분석 |

ABC 및 AMR의 Pawn 부분 구현 파일은 동일 클래스이므로 `Research/OwnerRecovery/Mover/`에 함께 둔다. 새 소스의 include는 `Private/` 기준 기능 경로 또는 같은 디렉터리 기준을 사용한다. 엔진 독립 헤더의 상대 include는 유지한다. `AIReplicationCore/Public/Detector`와 `AIReplicationNet/Public`(LanSessionSubsystem, SharpMoveSnapshot)은 공유 계약이다. 모듈 시작 헤더와 Python에서만 호출하는 JointMotionExtractor는 Private이다. C++의 public/protected/private 접근 지정자와 UCLASS/UPROPERTY/UFUNCTION은 별개이며 변경하지 않았다. 순수 C++ 알고리즘 헤더는 엔진 없이 테스트할 수 있도록 유지한다. [전체 의존 관계](../docs/Architecture/DependencyMap.md).
