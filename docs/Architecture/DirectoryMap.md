# 프로젝트 디렉터리 지도 — v3.2

```text
AIReplication/
  Config/  GE_AIReplication.uproject
  Content/
    Gameplay/{Framework,Combat}/
    Research/{StateSync,OwnerRecovery,ObserverSmoothing,SharpMovement,RootMotion}/
    Shared/{Characters,Input,LevelPrototyping}/
    Templates/{Combat,Platforming,SideScrolling}/
    __ExternalActors__/  __ExternalObjects__/
  Source/
    AIReplicationCore/{Public/Detector,Private}/
    AIReplicationNet/{Public,Private}/
    GEAnimationAnalysisEditor/Private/
    GE_AIReplication/
      GE_AIReplication.Build.cs
      Private/
        Gameplay/{Framework,Combat}/
        Research/{StateSync,OwnerRecovery,ObserverSmoothing,Integration,SharpMovement}/
        Templates/{Combat,Platforming,SideScrolling}/
  Scripts/{Build,Setup,Common,Editor,Experiments,Tests}/
  Tools/{Analysis,AnimationAnalysis,ReactionWarp,Tests}/
  docs/{Guides,Architecture,Research,Migration,Archive}/
  README.md  .gitignore
```

Source는 엔진 코드, Scripts는 실행 진입점, Tools는 분석 및 독립 테스트 구현, docs는 연구 이력과 현행 안내를 담는다. 메인 게임 모듈의 구현은 Private 내부에서 기능별 분리한다. Core/Net의 공유 헤더만 Public에 둔다. Content의 외부 패키지는 엔진 관리 영역이며 수동 이동/삭제 금지. 현재 Content 경로는 [v3.1 경로표](../Migration/v3_Content_PathMap.csv), Source 이동 기록은 [v3.2 정리](../Migration/v3_2_Stabilization.md)를 참고한다. 완료된 Content 이전 도구는 배포 본체에서 제외했다. 기존 역사 자료는 삭제하지 않는다.
