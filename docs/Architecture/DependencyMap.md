# 주요 의존 관계

| 출발 | 의존 대상 | 목적 |
|---|---|---|
| GE_AIReplication | AIReplicationCore / AIReplicationNet | 검출 / 네트워크 |
| GE_AIReplication | Mover / NetworkPrediction, CMC | 이동 |
| Research/StateSync/Movement | Research/ObserverSmoothing/CMC | v1 공통 CMC 상속 |
| Research/OwnerRecovery/Mover | Research/Integration/Mover, OwnerRecovery/Core 및 MovementRecovery | ABC 입력, 표시 필터, AMR |
| Research/Integration/Mover | OwnerRecovery/Core | 순수 XY 계산 |
| Research/OwnerRecovery/Experiments | OwnerRecovery/Mover | Ravs.PlayDemo / ABC.PlayDemo |
| GEAnimationAnalysisEditor | Tools/AnimationAnalysis, Tools/ReactionWarp | 에디터 Python 호출 |
| Research/StateSync/Experiments | Scripts/Experiments/A_StateSync | 패키지 실험 실행 |
| Research/SharpMovement/Measurement | Tools/Analysis/SharpMovement | 보고서 |
| Scripts/Experiments | Tools/Analysis, Scripts/Common | 데이터 처리 및 실행 결과 관리 |
| Tools/Tests/Movement | 순수 연구 헤더 및 B Python 실행/분석 | 엔진 독립 테스트 |

위 표에서 Research/는 메인 모듈의 `Private/Research/` 기준이다. 모듈 경계는 유지하고 Unreal 에셋/리플렉션 이름을 변경하지 않았다. GE_AIReplication의 PublicDependencyModuleNames 및 PublicIncludePaths는 제거하고 기존 의존 모듈은 PrivateDependencyModuleNames로 유지한다. Core/Net 공개 계약에 필요한 의존성은 Public, Net의 OnlineSubsystemUtils는 Private이다. GEAnimationAnalysisEditor의 Python 호출을 위한 기존 GE_AIReplication 의존성은 유지한다.
