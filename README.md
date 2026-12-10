# AIReplication — 네트워크 캐릭터 이동 품질 연구

**v3.2 · 구조 안정화** (2026-12-10) | Unreal Engine 5.8 | Windows 개발 환경

멀티플레이 이동에서 입력 상태 불일치, 조작자 러버밴딩 및 관찰자 화면의 튐을 줄이는 연구 프로젝트입니다. 서버 권위 이동과 표시 위치를 구분합니다.

## 처음 시작하기

1. UE 5.8 및 C++ 개발 환경을 준비하고 이 프로젝트를 짧은 경로에 압축 해제합니다.
2. `GE_AIReplication.uproject`의 Visual Studio 프로젝트 파일을 재생성하고 `GE_AIReplicationEditor Win64 Development`를 클린 빌드합니다. 이전 Binaries/Intermediate를 복사하지 않습니다.
3. 에디터를 연 뒤 PIE가 꺼진 상태에서 Output Log에 `ABC.PlayDemo`를 입력합니다. 두 클라이언트의 OWNER / OBSERVER 준비를 확인합니다.
4. OWNER에서 WASD, Shift, M, F/G; OBSERVER에서 J, K, O를 사용합니다. 정상망 확인 후 손실·지터를 적용합니다.

자세한 환경과 조작법: [빠른 시작](docs/Guides/QuickStart.md) · [실험 명령](docs/Guides/ExperimentCommands.md) · [빌드/패키징](docs/Guides/BuildAndPackage.md).

## 연구별 진입점

| 연구 | 기능 | 독립 연구 기반 | 문서 |
|---|---|---|---|
| A StateSync | 이동 상태 동기화 | CMC | [A](docs/Research/A_StateSync/README.md) |
| B OwnerRecovery | RAVS 표시 완화 / AMR 권위 이동 복구 | Mover 및 선행 CMC | [B](docs/Research/B_OwnerRecovery/README.md) |
| C ObserverSmoothing | Ada-T 관찰자 스무딩 | CMC | [C](docs/Research/C_ObserverSmoothing/README.md) |
| ABC Integration | A/B/C를 한 Pawn에 연결한 파일럿 | Mover | [ABC](docs/Research/ABC_Integration/README.md) |
| 선행 연구 | Enemy 급격한 이동 / Root Motion | CMC, 전투 | [SharpMovement](docs/Research/SharpMovement/README.md) · [RootMotion](docs/Research/RootMotion/README.md) |

## 폴더 안내

| 위치 | 역할 |
|---|---|
| [Source](Source/README.md) | 엔진 모듈, 게임 기능, 알고리즘 |
| [Scripts](Scripts/README.md) | 빌드, 실험 실행, 설정, 테스트 진입점 |
| [Tools](Tools/README.md) | 분석, 보고서, 독립 테스트 구현 |
| [docs](docs/README.md) | 설계, 연구별 실험, 이력, 실행 가이드 |
| Content / Config | Gameplay, Research, Shared, Templates; 에셋 참조 복구 설정 유지 |
| Saved | 실행 후 생성되는 결과. 배포 ZIP에는 없음 |

[전체 구조](docs/Architecture/DirectoryMap.md) · [의존 관계](docs/Architecture/DependencyMap.md) · [변경 이력](docs/Changelog.md) · [v3 이전 기록](docs/Migration/v3_PathMap.md) · [v3.2 정리 및 검증](docs/Migration/v3_2_Stabilization.md).

## 검증 범위 및 현재 한계

v3.2는 Content 이동 완료 후 모듈 경계와 불필요한 파일을 정리하는 버전이다. 이 ZIP은 기존 프로젝트 위에 덮어쓰지 말고 별도 폴더에 풀어야 한다. Core Redirects 289개는 유지한다. A/B/C 핵심 알고리즘의 성능 개선, A의 독립 ON/OFF, AMR 일반 맵/패키지 지원, 통합 8개 조건 자동 실험은 범위 밖이다. v2의 ABC는 A/C 이식 파일럿이며 원래 CMC와 동등한 구현/성능으로 간주하지 않는다. v3.1 클린 빌드는 사용자 확인 완료. v3.2의 독립 테스트는 통과했으나 새 구조의 UE 5.8 UHT/빌드/PIE/Blueprint/패키징 및 Windows PowerShell 실기 검증은 필요하다. [검증 기록](docs/Migration/v3_2_Stabilization.md).
