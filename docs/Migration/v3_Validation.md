# v3 구조 개편 검증 기록

> v3 당시 검증 기록이다. 최신 검증은 [v3.2 정리](v3_2_Stabilization.md)를 참고한다.

2026-12-10 · 기준 `AIReplication_ABC_Integration_v2.zip`

## 변경 범위

- v2 파일 1,339개 중 Source/Scripts/Tools/docs의 402개를 전수 매핑했다. 373개 이동, 25개 동일 경로, 4개 Python bytecode 캐시 제외. 기존 비캐시 파일 1,335개는 모두 대응되는 경로에 존재한다.
- Content 929개, Config 7개 및 uproject는 원본 바이트와 동일하다. 모듈·UCLASS/USTRUCT 이름, 실험 명령, 출력 스키마, 알고리즘 계산식은 변경하지 않는 구조 개편이다. 별도 모듈 신설, Content 이동, 일반 게임 통합은 하지 않았다.
- C++ include 253개 위치를 갱신했다(일부 엔진 독립 헤더는 최종적으로 상대 경로 사용). Build.cs, Python import/프로젝트 루트, PowerShell 상대 경로, 에디터의 Python/PowerShell 호출 경로를 갱신했다.
- 기존 개발 기록을 보존하고, 과거 존재하지 않는 문서나 결과 링크는 역사적 참조임을 표기했다. 과거 폐기된 스크립트 이름은 일부 역사 기록에 남는다. 현재 실행은 새 Guides/ 및 연구별 README를 기준으로 한다. 이전 경로 호환 래퍼는 제공하지 않는다.
- 신규 파일: 최상위/폴더/연구 README, Guides/Architecture/Migration/Changelog, .gitignore, 독립 테스트 실행기. 새 Saved 결과는 배포에 포함하지 않는다.

## 실행한 검증

| 검증 | 결과 |
|---|---|
| 이동 대상 경로 충돌 / 누락 | 없음 |
| C++ 독립 테스트 5종 (g++ C++17, -O2 -Wall -Wextra -Werror) | PASS |
| Python 이동 테스트 9개 | PASS |
| 새 `Scripts/Tests/RunMovementTests.py` 실행 | PASS |
| 모든 Python 파일 AST 파싱 (38개) | PASS |
| 주요 Python CLI 7개 `--help` 실행 | PASS |
| SharpMovement 합성 입력 4개 모드 생성 및 분석 보고서 | PASS (합성 데이터, 실제 UE 실험 아님) |
| 기존 AmrCheckpointTests.zip 재분석 (v2와 v3 각각 실행) | 84/84, 42/42; 출력 파일 내용 동일 |
| 프로젝트 내부 이동 include 경로 정적 확인 | 확인 대상에서 누락 없음 |
| Content / Config / uproject 원본 동일성 | PASS |
| Markdown 상대 파일/폴더 링크 검사 | PASS (명시적 과거 자료의 미포함 표기는 제외) |
| ZIP CRC, 이전표와 실제 파일 대응 | PASS |

독립 테스트는 Mover/CMC의 실제 엔진 동작을 검증하지 않는다. AMR 데이터는 기존 실험 재분석이며 새 UE 실행이 아니다.

## 아직 필요한 검증

- Windows PowerShell 실제 실행 및 dry-run (이 환경에는 pwsh가 없다).
- UE 5.8 C++/UHT 클린 빌드, Blueprint compile, PIE 및 LAN 패키징.
- A, B, C, A+C, ABC 개별/통합 회귀 실행. AMR 일반 맵/패키지 지원 및 8조합 정량 실험은 아직 구현 범위 밖이다.
- AnimationAnalysis 및 ReactionWarp의 Unreal/Windows 전용 테스트와 의존성 설치는 이번 실행 검증 범위 밖이다.
- Markdown 앵커의 실제 렌더러별 동작은 검증하지 않았다. 외부 링크 및 역사 기록에 나오는 과거 파일/실험 경로의 복원은 하지 않았다.

기존 v2 위에 덮어쓰면 이동된 C++ 파일이 중복으로 남을 수 있다. 반드시 별도 폴더에 압축을 풀고 프로젝트 파일을 재생성한다.
