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

위 표는 주요 의존 경로만 정리한 것으로 완전한 호출 그래프가 아니다. 모듈 경계는 유지하고 Unreal 에셋/리플렉션 이름을 변경하지 않았다.
