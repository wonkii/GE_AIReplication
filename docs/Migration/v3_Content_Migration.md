# Content 구조 이전 — v3.1 준비본 (2026-12-10)

> 역사 기록: 아래는 v3.1 이전 준비 당시의 절차이다. 현재 v3.2에서는 이전이 완료되었으며 아래 이동/갱신 명령을 실행하면 안 된다. 기존 도구는 별도 퇴역 보관본으로 분리했다. 최종 목적지는 [경로표](v3_Content_PathMap.csv) 및 [manifest](v3_1_ContentManifest.json), 현행 상태는 [v3.2 정리](v3_2_Stabilization.md)를 참고한다.

## 목표 구조

```text
Content/
├── Gameplay/
│   ├── Framework/{Blueprints,Maps,Materials}/
│   └── Combat/{Animations,Analysis,Input,ExternalAnimations}/
├── Research/
│   ├── StateSync/{Maps,Blueprints,_GENERATED}/
│   ├── OwnerRecovery/{Maps,Blueprints}/
│   ├── ObserverSmoothing/{Maps,Blueprints,Materials}/
│   ├── SharpMovement/{Maps,Blueprints,Data}/
│   └── RootMotion/Maps/
├── Shared/{Characters,Input,LevelPrototyping}/
├── Templates/{Combat,Platforming,SideScrolling}/
├── __ExternalActors__/     # 엔진 관리
└── __ExternalObjects__/    # 엔진 관리
```

ABC는 OwnerRecovery의 Lv_LocalRubberbandCompare를 재사용하므로 새 맵을 만들거나 복사하지 않는다. 나중에 ABC 전용 에셋이 생길 때 Research/Integration을 추가한다. Lv_Jang은 A와 전투 연구의 공유 맵이지만 A의 주요 진입점이므로 StateSync에 배치한다. C의 BP_RubberbandCharacter와 BP_RubberbandGameMode는 기존 ThirdPerson에서 분리한다. 캐릭터, 스켈레톤, 애니메이션, 머티리얼 등은 의존성이 있으므로 삭제 또는 병합하지 않는다. 이름 및 내부 UObject 이름은 바꾸지 않는다.

### 전수 분류

- 일반 에셋 273개(Research 12, Gameplay 19, Shared 184, Templates 58)
- 맵 11개(외부 패키지 동반 6, 파일 목록에서 외부 패키지 없는 맵 5)
- 모델링 생성 메시 1개(수동 확인)
- 외부 액터 588개, 외부 오브젝트 56개(엔진 관리; 개별 이동 금지)
- 외부 오브젝트 중 `__ExternalObjects__/JWJ/Lvl_ThirdPerson/`의 2개는 동일 경로의 원본 맵이 ZIP에 없음. 삭제하지 말고 에디터에서 소유 관계 확인.

`v3_Content_PathMap.csv`에 929개 파일을 기록했다. 외부 패키지는 목적지를 임의로 산출하지 않는다.

## 0. 준비

1. 원본 v3를 별도로 보관하고 새 작업 복사본을 만든다. 가능하면 Git 커밋으로 기준선을 고정한다.
2. 준비본 ZIP을 프로젝트 루트에 풀거나 이미 도구를 포함한 전체 준비본을 사용한다. 기존 Source/Config를 아직 수정하지 않는다.
3. UE 5.8 클린 빌드와 기존 A/B/C/ABC PIE가 정상인지 먼저 확인한다. 실패한다면 v3 기준선 문제부터 해결한다.
4. PIE를 끝내고 열려 있는 에셋 편집 창을 닫는다. Save All. Python Editor Script Plugin이 활성화되어 있어야 한다(기존 uproject에서 활성화됨). 모든 작업은 에디터가 동시에 한 개만 열린 상태로 진행한다.

## 1. 사전 검사 (변경 없음)

에디터 Output Log의 콘솔 모드를 Python으로 바꿔 다음을 입력한다. 프로젝트 위치는 자동으로 계산한다.

```python
import runpy, unreal; from pathlib import Path; m = runpy.run_path(str(Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())) / 'Scripts/Editor/ContentMigration/EditorMigration.py')); m['preview']()
```

`Saved/ContentMigration/preview.json`에 285개 이동 후보의 상태가 기록된다. 최초 정상 기준선은 pending 285, blocked 0이어야 한다. pending은 원본만 존재, moved는 실제 대상 패키지 존재 및 원본이 없음/redirector, blocked는 기타 상태(충돌, 누락 등)이다. blocked가 있으면 작업 중단하고 확인한다. 에디터 API 호출은 여기서 실검증하지 못했다.

일반 Python(터미널)에서도 변경 예정 텍스트를 확인할 수 있다. 프로젝트 루트에서:

```powershell
python Scripts/Editor/ContentMigration/UpdateContentReferences.py
```

`Saved/ContentMigration/text_reference_changes.diff`에 전체 변경 예정 내용을 기록한다. 이 단계에서 텍스트를 바꾸지 않는다.

## 2. 일반 에셋 이동 (에디터 Python)

아래 호출을 한 그룹씩 실행한다. 매 그룹마다 Save All, 에셋이 새 폴더에 있는지 확인한다. `apply=True`는 실제 이동이다. `apply=False`는 그룹별 미리보기다. 실패하면 자동으로 계속 진행하지 않으므로 보고서와 원인을 확인한다. 완료한 항목은 재실행 시 건너뛴다. 파일 탐색기로 .uasset을 이동하지 않는다.

```python
m['move_group']('Research', apply=True)
```

```python
m['move_group']('Gameplay', apply=True)
```

```python
m['move_group']('Shared', apply=True)
```

```python
m['move_group']('Templates', apply=True)
```

다른 작업을 하지 않는 상태에서만 실행한다. 이동 API가 에셋/참조를 저장할 수 있고, 스크립트는 매 항목 저장을 요청한다. 참조 수정이 완료되기 전에는 redirector를 지우지 않고 기존 실행 명령도 사용하지 않는다. 중간 실패 시 상태가 부분 적용되었을 수 있으므로 원본 백업에서 복구하거나 preview로 상태를 다시 확인한다.

## 3. 맵 이동 (수동, 엔진 기준)

일반 에셋 이동 후 별도 작업한다. 기존 맵에서 액터 수, World Settings, GameMode, World Partition 여부 및 Level Blueprint를 기록한다. 외부 패키지 존재 여부만으로 World Partition 여부를 확정할 수 없다. WP가 아닌 맵은 Content Browser에서 Move를 사용하고, 외부 액터가 있는 비-WP 맵은 OFPA 지원 여부 및 외부 파일 보존을 확인해 에디터가 지원하는 방식으로만 옮긴다. 현재 열린 맵을 직접 이동하지 말고 다른 맵을 열어 둔다.

| 기존 /Game 경로 | 새 /Game 경로 | 외부 패키지 |
|---|---|---|
| `/Game/JWJ/Lv_Jang` | `/Game/Research/StateSync/Maps/Lv_Jang` | 있음 |
| `/Game/SCB/LocalRubberband/Lv_LocalRubberband` | `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberband` | 목록에 없음 |
| `/Game/SCB/LocalRubberband/Lv_LocalRubberbandCompare` | `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandCompare` | 목록에 없음 |
| `/Game/SCB/LocalRubberband/Lv_LocalRubberbandManual` | `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandManual` | 목록에 없음 |
| `/Game/SharpMovementExperiment/Maps/SharpMovementExperiment` | `/Game/Research/SharpMovement/Maps/SharpMovementExperiment` | 목록에 없음 |
| `/Game/ThirdPerson/Lvl_ThirdPerson` | `/Game/Gameplay/Framework/Maps/Lvl_ThirdPerson` | 있음 |
| `/Game/Variant_Combat/Lvl_Combat` | `/Game/Templates/Combat/Maps/Lvl_Combat` | 있음 |
| `/Game/Variant_Platforming/Lvl_Platforming` | `/Game/Templates/Platforming/Maps/Lvl_Platforming` | 있음 |
| `/Game/Variant_SideScrolling/Lvl_SideScrolling` | `/Game/Templates/SideScrolling/Maps/Lvl_SideScrolling` | 있음 |
| `/Game/YHJ/Lv_HitWallTest` | `/Game/Research/RootMotion/Maps/Lv_HitWallTest` | 있음 |
| `/Game/YHJ/Rubberband/Lv_Rubberband` | `/Game/Research/ObserverSmoothing/Maps/Lv_Rubberband` | 목록에 없음 |

World Partition으로 확인된 맵은 에디터를 닫고 공식 WorldPartitionRenameDuplicateBuilder의 `-Rename`을 이용할 수 있다. 처음에는 별도 백업 복사본에서 연습하고, 실제 엔진 로그와 새 레벨의 액터를 검증한다. 아래는 Lv_Jang 예시이며 경로는 자신의 설치 위치로 바꾼다. `-Rename`은 원본 맵 경로를 변경하므로 작업 복사본에서만 실행한다.

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' 'D:\AIReplication\GE_AIReplication.uproject' '/Game/JWJ/Lv_Jang' -run=WorldPartitionBuilderCommandlet -SCCProvider=None -builder=WorldPartitionRenameDuplicateBuilder -NewPackage=/Game/Research/StateSync/Maps/Lv_Jang -Rename
```

다른 맵도 표의 경로를 적용한다. Lv_Jang은 기본 시작 맵이므로 마지막에 이동하는 편이 좋다. 기존 설정은 아직 이전 경로를 가리키므로, 재실행이 필요하면 새로 이동한 유효한 맵 경로를 에디터 명령줄 인자로 명시한다(예: uproject 뒤에 `/Game/Research/StateSync/Maps/Lv_Jang`). 설정 및 C++ 경로 갱신 전에는 PIE/데모를 실행하지 않는다. WP 빌더로 이동할 때 다른 패키지 참조까지 모두 자동 수정된다고 가정하지 않는다. Reference Viewer, 맵 로드, Map Check로 확인하고 필요한 참조는 에디터에서 수정한다. 새 외부 패키지의 액터 GUID 및 수가 일치하는지 검증한다. 외부 패키지를 수동 복사/삭제하지 않는다.

`JWJ/_GENERATED/wonkii/Box_0CE4347D`는 실제 맵에서 참조되는지 확인한 후 Content Browser를 통해 `Research/StateSync/_GENERATED/wonkii/Box_0CE4347D`로 옮긴다. 에디터가 이동을 지원하지 않거나 참조가 깨지면 보류하고 이전표 및 이후 절차를 수정한다.

## 4. 텍스트 경로 반영

모든 맵 및 일반 에셋 이동이 완료되고 Save All을 수행한 다음, 에디터 Python 콘솔에서 1단계의 m을 다시 로드하고 실행한다.

```python
m['verify_destinations']()
```

285개 대상이 실제로 저장되어 있으며 예전 패키지에 일반 에셋이 중복되지 않는지 검사한다. `Saved/ContentMigration/verified_destinations.json`이 생성된다. 이 결과는 참조 또는 액터 검증 통과를 뜻하지 않는다. 에디터를 완전히 종료한 후 터미널에서:

```powershell
python Scripts/Editor/ContentMigration/UpdateContentReferences.py
python Scripts/Editor/ContentMigration/UpdateContentReferences.py --apply --editor-closed
```

새 패키지 경로, C++ 로드 경로, 시작 맵, Cook 맵, 실험 스크립트, 현행 문서의 `/Game/` 경로를 갱신한다. 사전 확인 기록 및 실제 대상 파일을 확인하지 못하면 중단한다. 수정 전 텍스트는 Saved/ContentMigration/text_backup_*에 보관한다. Archive 및 Migration의 역사 기록은 제외한다. 기존 `/Game/Maps` Asset Manager 탐색 규칙은 알고리즘과 패키징 정책 변경을 피하기 위해 유지한다(실제 기존에 해당 폴더가 없으며 새 경로에서 Asset Manager 맵 검색을 사용한다면 별도 수정 및 검증 필요). 직접 작성된 문자열, 에셋 내부 Soft Reference, 플러그인 설정, 새로 추가된 파일은 별도 확인해야 한다.

## 5. 마무리 및 검증

- 프로젝트 파일 재생성, UE Development Editor/Win64 클린 빌드.
- 각 맵 열기, Map Check, WP 액터 로드, 주요 Blueprint/Animation Blueprint Compile, Reference Viewer, Asset Audit 확인.
- 모든 예전 경로의 참조를 확인한 다음 Content Browser의 Fix Up Redirectors in Folder를 실행. 삭제할 수 없는 redirector나 외부 패키지를 강제로 삭제하지 않는다. 에디터를 닫고 필요 시 공식 ResavePackages -fixupredirects 절차를 별도로 검토한다.
- A: SprintTrial.TapCompare 1, A+C: rb.SprintTrials 2, B: Ravs.PlayDemo, C: rb.Batch, ABC: ABC.PlayDemo. 기존 CLI/콘솔 명령은 유지한다. 기존 Cook 맵 8개의 새 경로, 패키징/접속 테스트 확인.
- `python Scripts/Tests/RunMovementTests.py` 실행. 실패하면 전체 변경 백업으로 복구하고 확인한다.
- 모든 검증 통과 이후에만 v3.1 Content 정리 완료로 기록한다. `README.md`, `docs/Architecture/DirectoryMap.md`와 연구별 README의 폴더 설명을 갱신한다(자동 갱신은 `/Game/` 문자열에 한정).

## 참고: Epic 공식 문서

- [World Partition Builder Commandlet Reference](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/world-partition-builder-commandlet-reference)
- [Asset Redirectors](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/asset-redirectors-in-unreal-engine)
- [EditorAssetLibrary 5.8](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/EditorAssetLibrary?application_version=5.8)

## 준비본 검증 범위

실제 v3의 파일 목록에 대해 이전 대상 및 목적지 충돌 검사, Python 문법 검사, 텍스트 경로 변경 미리보기, 사전 확인 기록이 없을 때 변경 거부를 검사했다. UE 에디터 API, 실제 패키지 이름 변경, 외부 액터 무결성, UHT/PIE/Cook은 이 환경에서 검증할 수 없다. 에셋 파일 자체는 수정하지 않았다.
