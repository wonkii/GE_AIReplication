# Tools — 분석 및 검증 구현

실험 실행은 Scripts, 결과 분석은 Tools로 구분한다. Python 3.10 이상 권장. UE 의존 스크립트는 에디터 환경에서만 실행한다.

| 경로 | 역할 |
|---|---|
| [Analysis/Common](Analysis/Common/) | 결과 경로, 수집, README 생성 |
| [Analysis/B_OwnerRecovery](Analysis/B_OwnerRecovery/) | TX/AMR 및 체크포인트 분석 |
| [Analysis/C_ObserverSmoothing](Analysis/C_ObserverSmoothing/) | 관찰자 스무딩 지표, sweep, replay |
| [Analysis/SharpMovement](Analysis/SharpMovement/) | Enemy 이동, 네트워크 비용, 합성 데이터 |
| [Analysis/RootMotion](Analysis/RootMotion/) | 피격/벽 충돌 분석 |
| [AnimationAnalysis](AnimationAnalysis/) | 관절 추출 및 PELT 분석, 보고서 (별도 requirements) |
| [ReactionWarp](ReactionWarp/) | 피격 모션 비교 및 보고서 |
| [Tests/Movement](Tests/Movement/) | 독립 C++17 및 Python 단위 테스트 |

```powershell
python Scripts/Tests/RunMovementTests.py
python Tools/Analysis/B_OwnerRecovery/analyze_amr_checkpoint.py --help
python Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py --help
```

[실험 결과물 안내](../docs/Guides/ResultsAndArtifacts.md) · [SharpMovement 분석](../docs/Guides/SharpMovement_Analysis.md).
