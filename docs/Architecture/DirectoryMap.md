# 프로젝트 디렉터리 지도

```text
AIReplication/
  Config/  Content/  GE_AIReplication.uproject
  Source/
    AIReplicationCore/  AIReplicationNet/  GEAnimationAnalysisEditor/
    GE_AIReplication/
      Gameplay/{Framework,Combat}/
      Research/{StateSync,OwnerRecovery,ObserverSmoothing,Integration,SharpMovement}/
      Templates/{Combat,Platforming,SideScrolling}/
  Scripts/{Build,Setup,Common,Editor,Experiments,Tests}/
  Tools/{Analysis,AnimationAnalysis,ReactionWarp,Tests}/
  docs/{Guides,Architecture,Research,Migration,Archive}/
  README.md  .gitignore
```

Source에는 엔진 코드, Scripts에는 실행 진입점, Tools에는 분석 및 독립 테스트 구현을 둔다. 연구 이름은 StateSync(A), OwnerRecovery(B), ObserverSmoothing(C), Integration(ABC)로 통일한다. 기존 Content 폴더 이름은 에셋 참조 보호를 위해 바꾸지 않는다. [Source](../../Source/README.md) · [Scripts](../../Scripts/README.md) · [Tools](../../Tools/README.md) · [전체 파일 이전표](../Migration/v3_PathMap.md).
