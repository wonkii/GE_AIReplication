# 통합 및 코드 정리 검증 기록 — 2026-12-07

## 통합 기준

기준 파일은 업로드된 `AIReplication.zip`이다. 원본에는 Cleanup 시점의 11개 LocalRubberband 소스 파일이 이미 존재했다. 이후 제공된 패치의 Source/Scripts/Tests/Validation을 아래 순서로 통합했다(설치용 일회성 스크립트 및 중복 README는 제외).

1. TX_Recovery_Cleanup_Patch.zip
2. TX_Display_Isolation_Patch.zip
3. TX_Automated_Validation_Patch.zip
4. TX_Parallel_Validation_Patch.zip
5. TX_Parallel_Launcher_Hotfix.zip
6. TX_Parallel_PIE_Port_Hotfix.zip
7. TX_Recovery_Stabilization_Patch.zip
8. TX_Camera_Follow_Hotfix.zip

이는 업로드된 파일을 기준으로 재구성한 통합본이다. 사용자 PC에만 존재하는 추가 변경은 확인할 수 없다. 기존 프로젝트와 별도 폴더에 압축 해제하며, Saved 및 기존 프로젝트를 덮어쓰지 않는다.

## 코드 감사 및 결정

| 대상 | 판단 및 처리 |
|---|---|
| LocalRubberbandMoverPawn.h/.cpp | 전체 소스에서 호출 없는 비반영 `IsRecovering()` 삭제. preset 0 복귀 API/백업 구조/분기 삭제. 호출부는 2 초기값 및 1~3 순환만 사용하며, 1~3 적용 코드는 동일. 최신 카메라 패치 대비 30줄 감소(22 cpp + 8 h). |
| TxRecoveryState.h, TxInputSequence.h | ACK, 독립 이동, 복구 계산, 입력 마커에 필요. 최신 코드 그대로 유지. |
| LocalRubberbandComparisonSubsystem.* / TxTestPlan.h | 단일 데모, 손실 주입, 자동 검증 및 계측에 필요. 이름에 Comparison이 남아 있지만 구 알고리즘 비교 기능은 없음. UE 반영 클래스 및 에셋 경로 유지. |
| LocalRubberbandCharacter, MovementComponent, InputScriptComponent | 기존 BP_LocalRubberbandCharacter, BP_LocalRubberbandGameMode, BP_LocalRubberbandCharacter_Clean 에셋의 네이티브 타입 참조를 바이너리 문자열에서 확인. 호환 코드와 필드는 유지. 실제 UE Asset Registry/Blueprint 의존성 및 로드 검증 없이 삭제하지 않음. |
| 구 R0~R15 구현 및 실행 스크립트 | Cleanup의 제거 목록과 Tools/Ravs, Scripts/LocalRubberband, LocalRubberband 소스 목록 확인: 이미 원본에 없음. 재추가하지 않음. |
| Python 캐시 | 원본의 .pyc 4개 및 __pycache__ 디렉터리 정리. 재생성 가능. |
| AI/Enemy, SharpMovement, RootMotion, 전투, AnimationAnalysis 등 | 별도 연구이며 현재 TX 경로에서 직접 사용되지 않는다는 이유만으로 삭제하지 않음. 전체 프로젝트의 모든 기능과 에셋 참조에 대한 런타임 감사가 아님. |
| Content/Config/프로젝트 설정 | 캐시를 제외한 원본 Content 929개 파일과 Config 및 .uproject 보존. 설정 변경 없음. |

## 문서 및 실험 자료

- `docs/README.md`의 오래된 LocalRubberband 실행 링크를 현행 문서로 교체. `00~04` 기존 본문은 보존하고 최신 기준 안내 및 버전별 변경을 추가. `05`를 현행 사양으로 재작성하고 기존 05는 `docs/Archive/Ravs/TX_Cleanup_20261207.md`로 보관.
- `docs/Ravs`의 별도 과거 가이드 및 오프라인 자료 11개 파일을 그대로 `docs/Archive/Ravs`로 이동. 해당 문서의 옛 명령·링크는 역사적 기록이며 현행 실행 지침이 아님. 다른 연구 문서는 유지. 과거 문서의 링크 전체를 복구하거나 역사적 주장 전체를 재검증한 것은 아님.
- `Validation/Runs`에 사용자가 업로드한 네 실험 ZIP 원본 보존. 앞의 두 실행은 초기화 실패, 뒤의 두 실행은 실측 성공. 원본 ZIP을 수정하지 않음. `Validation/previous_trace_detection_replay.csv`는 Stabilization의 기존 로그 감지 재생 자료.

## 이번 정리에서 실제 실행한 검증

| 검증 | 결과 |
|---|---|
| C++17 `Tests/test_tx_recovery.cpp` | 통과(60/120Hz 독립 평면/ACK/복구 계산) |
| C++17 `Tests/test_tx_plan.cpp` | 통과(54개 고유 조건 및 Worker 1~8 분할) |
| `Tests/test_tx_analysis.py` | 통과(합성 CSV, 누락/중복/기준선 검증) |
| `Tests/test_tx_parallel.py` | 통과(모의 에디터 2개, 수집/실패 보존, 실제 UE 아님) |
| 네 실험의 원본 재분석 | 216개 verdict 모두 원본과 일치. INCOMPLETE 108개는 실제 이동 실측이 아님. |
| 이전 감지 replay 재현 | 기존 Validation CSV와 일치 |
| 최신 Camera 패치 대비 소스 비교 | Pawn의 카메라 미사용 분기 및 미사용 getter만 추가 정리, 이동/복구 함수는 동일 |
| 실제 UE 5.8 UHT/UBT 및 PIE | 이번 환경에서는 실행 불가, 미검증 |

Linux 환경의 독립 테스트만 실행했다. 최신 카메라 수정 및 정리 이후 실제 UE 54회 결과는 새로 생성되지 않았다. 실제 서버의 독립 표시 경로 승인 기능은 아직 없으며, 정상 통신 backlog 증가 및 장기 방향 전환 문제는 남아 있다. 다음 작업은 04의 마지막 절을 참조한다.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

### 입력 아카이브 확인
제공된 최신 AIReplication.zip과 v0.2 패치 16파일 비교: 15개 일치, 루트 README_AMR_PATCH.md 1개 누락. 내용은 07 현행 절로 통합. 기존 Tests/ 및 Validation/ 원본 자료 미포함(과거 절의 보존 설명은 당시 이력). 이전 테스트 4개와 실험 원본은 제공된 파일에서 복구 불가. 기존 Legacy 문서/에셋 호환 코드/다른 연구 모듈은 유지.

### 정리/검증
미사용 필드 3개, 중복 로그 조건 및 주석 정리. 서버 observed velocity 유지. 관측/자동 실험 코드 추가, 55:45/충돌 및 이동 정책 변경 없음. 기존 TX 실험 CSV 스키마 유지. C++ 코어/계획/관측 및 Python 합성 분석 테스트 통과. UHT/UBT, 실제 PIE/Blueprint 로딩/맵 설정은 미검증.
