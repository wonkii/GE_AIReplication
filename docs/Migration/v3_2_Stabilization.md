# v3.2 구조 안정화 및 정리

2026-12-10 · 입력 기준: 사용자 업로드 `AIReplication.zip` (v3.1 Content 이전 후).

## 범위와 결정

- `GE_AIReplication` 내부 C++ 파일 235개를 `Private/` 아래 기존 Gameplay/Research/Templates 하위 구조와 모듈 진입점으로 이동. 프로젝트의 다른 세 모듈에서 메인 모듈 헤더를 직접 사용하는 include가 발견되지 않아 빈 Public 디렉터리를 만들지 않았다. 모든 기존 의존 모듈은 Private으로 유지했다. 외부 C++ 모듈이 나중에 필요한 계약만 Public으로 올린다.
- Core와 Net의 모듈 시작 헤더, Editor의 JointMotionExtractor 헤더를 Private으로 이동. Core Detector 및 Net의 LanSessionSubsystem/SharpMoveSnapshot은 실제 공유 계약이므로 Public 유지. OnlineSubsystemUtils만 Net의 Private 의존성으로 이동. 에디터의 게임 모듈 의존성은 Python 호출 대상의 로딩을 고려해 유지.
- C++ 접근 지정자, API 매크로, 모듈명, UCLASS/USTRUCT/UENUM/UPROPERTY/UFUNCTION 이름, 함수 실행 로직, 실험 명령과 결과 형식을 변경하지 않는다. UHT 및 Blueprint 호환성은 엔진에서 다시 확인해야 한다.
- 내용이 include 및 주석뿐인 구현 파일 7개를 제외한다. 헤더와 reflected 타입은 그대로 유지한다. 나머지 함수는 C++ 직접 호출이 없어도 Blueprint/Python/엔진 콜백/실험 콘솔에서 쓰일 수 있으므로 제거하지 않았다.

- `Source/GE_AIReplication/Templates/SideScrolling/UI/SideScrollingUI.cpp`
- `Source/GE_AIReplication/Templates/SideScrolling/Interfaces/SideScrollingInteractable.cpp`
- `Source/GE_AIReplication/Templates/Combat/UI/CombatLifeBar.cpp`
- `Source/GE_AIReplication/Templates/Combat/Interfaces/CombatDamageable.cpp`
- `Source/GE_AIReplication/Templates/Combat/Interfaces/CombatAttacker.cpp`
- `Source/GE_AIReplication/Templates/Combat/Interfaces/CombatActivatable.cpp`
- `Source/AIReplicationNet/Private/SharpMoveSnapshot.cpp`

- 완료된 `EditorMigration.py`, `UpdateContentReferences.py`, 최상위 `ReconcileContentPaths.py`는 현행 프로젝트에서 제거. 기존 경로와 스크립트는 별도 `AIReplication_v3_1_retired_migration_tools.zip`에 보관했다. `manifest.json`은 `docs/Migration/v3_1_ContentManifest.json`으로 이동. 이전 검증/경로표는 보존한다. 보관본은 과거 작업 복원용이며 현재 프로젝트에 덮어쓰지 않는다.
- `Config/DefaultEditorPerProjectUserSettings.ini`는 Content Browser 선택 경로만 담고 있어 제외. `.gitignore`에 Python bytecode와 OS 메타데이터 제외 규칙 복구.
- `DefaultGame.ini`의 프로젝트 표시명은 AIReplication으로 변경. Map 탐색용 양의 Asset Manager 규칙을 실제 Gameplay/Research/Templates 루트로 갱신. 이전 엔진 기본값을 제거하기 위한 음의 규칙과 기존 MapsToCook 8개는 유지. 패키징 영향은 엔진에서 확인 필요.
- ZIP에서 `#UXXXX`로 저장된 한글 문서 파일명 41개를 실제 한글로 복원해 현행 링크와 일치시켰다. 연구 원문 및 역사 기록 보존. 현행 문서의 소스 경로, Content 구조 및 실행 안내를 갱신.

## 변경하지 않은 영역

Content 전체 929개(일반 에셋 및 맵 285개, 외부 패키지 644개)는 사용자 제공 ZIP의 원본 바이트를 그대로 유지한다. DefaultEngine.ini의 PackageRedirects 289개를 제거하거나 변경하지 않는다. Blueprint 호환용 LocalRubberband CMC 클래스/구형 직렬화 필드, 템플릿 및 관련 연구/실험/테스트를 삭제하지 않는다. 플러그인 설정 및 .uproject, 빌드 Target, 기존 Cook 대상 유지. 

## 적용 방법

1. v3.1 프로젝트와 Saved 실험 결과를 보존한다. v3.2 ZIP을 별도 빈 폴더에 압축 해제한다. **기존 프로젝트에 덮어쓰지 않는다.** 이동 전 .cpp/.h가 남으면 중복 정의 및 UHT 오류가 발생할 수 있다.
2. `GE_AIReplication.uproject`의 프로젝트 파일을 재생성한 뒤 UE 5.8 Development Editor Win64 클린 빌드.
3. 대표 캐릭터/BlendSpace 및 11개 맵의 참조 확인. A/B/C/A+C/ABC 개별 회귀 테스트, 전투/SharpMovement/템플릿 smoke 테스트, 패키징 필요 시 기존 8개 Cook 맵 점검.
4. 엔진 독립 테스트: `python Scripts/Tests/RunMovementTests.py`. 엔진 빌드와 실제 멀티플레이 시험을 대체하지 않는다.

## 검증

아래 결과는 배포 ZIP을 만들기 전 정적 검사와 엔진 독립 테스트에 한정된다. v3.1 클린 빌드는 사용자 확인 완료이며 v3.2에는 그대로 승계되지 않는다.

| 검증 | 결과 |
|---|---|
| 원본 Content 929개 경로 및 전체 바이트 일치 | PASS |
| manifest 285개 목적지 일치 / Core Redirects 289개 및 목적지 검사 | PASS |
| 보존된 C++ 헤더/구현 250개 원본 바이트 일치 | PASS |
| 프로젝트 로컬 C++ include 437개 위치, 모듈 간 Private 접근 금지 | PASS (정적) |
| 독립 C++ 테스트 5종 / Python 이동 단위 테스트 9개 | PASS |
| Python AST 38개 | PASS |
| 현행 Markdown 상대 링크 353개 (Archive/Migration 제외) | PASS |
| 기존 명시적 Cook 맵 8개 / uproject 원본 유지 | PASS |
| UE 5.8 UBT/UHT, Blueprint, 맵, 네트워크 PIE, 패키징 | 미검증 — Windows UE 환경 필요 |

검증 로그의 일부 누락 CSV 메시지는 불완전 입력을 의도적으로 생성하는 Python 음성 테스트에서 발생했다. 9개 테스트 모두 성공했다. 외부 UE 플러그인과 프로젝트 밖 C++ 소비자, 생성 코드의 경로 처리는 정적 확인 범위를 벗어난다.
