# 실험 결과 관리

실행 결과는 `Saved/` 하위에 생성된다. v3는 출력 경로 및 CSV 스키마를 변경하지 않는다. 이 배포에는 과거 Saved 결과가 들어 있지 않다. 버전·조건·역할·seed·반복 번호 및 원본 로그와 함께 별도 백업한다. `.gitignore`는 Saved를 제외하지만 필요한 연구 자료의 별도 보관이 필요하다.

| 연구 | 확인할 위치 |
|---|---|
| A | `Saved/Tasks/` 및 각 SprintTrial 실행 로그/Manifest |
| B | `Saved/AmrCheckpointTests/`, 기존 TX/AMR 실행 경로 ([상세 가이드](../Research/B_OwnerRecovery/08_AMR_Checkpoint_OBS.md)) |
| C | `Saved/Experiments/Rubberband/` |
| ABC | `Saved/ABCIntegration/<GUID>/owner.csv`, `observer.csv` |
| SharpMovement / RootMotion | 실험별 `Saved/Experiments/`, `Saved/Tasks/` 등 (각 가이드 참고) |

분석 도구의 `--help`를 먼저 확인하고 원본 디렉터리와 결과 디렉터리를 구분한다. [Tools](../../Tools/README.md) · [기존 Saved 관리 규칙](../Archive/Workflow/Saved_결과물_관리.md). ABC 기록은 수동 파일럿으로 기존 개별 연구의 개선율을 합산하지 않는다.
