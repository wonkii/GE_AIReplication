# Scripts — 실행 진입점

프로젝트 루트에서 실행하는 예시이며 기존 인자와 콘솔 명령은 유지한다. Windows PowerShell 스크립트는 `#Requires` 및 각 파일 param을 먼저 확인한다.

| 폴더 | 대표 파일 |
|---|---|
| [Build](Build/) | PackageLan.ps1 |
| [Setup](Setup/) | SetupAnimationAnalysis.ps1 |
| [Common](Common/) | NewSavedTask.ps1 (결과 경로 생성) |
| [Editor/AssetSetup](Editor/AssetSetup/) | Unreal Python 에셋 설정; 에디터에서만 실행 |
| [Experiments/A_StateSync](Experiments/A_StateSync/) | RunSprintCostTrial.ps1, OpenSprintTapClients.ps1, CompareSprintTrials.ps1 |
| [Experiments/B_OwnerRecovery](Experiments/B_OwnerRecovery/) | run_amr_checkpoint.py, run_tx_parallel.py |
| [Experiments/C_ObserverSmoothing](Experiments/C_ObserverSmoothing/) | RunRubberbandProcess.ps1 |
| [Experiments/SharpMovement](Experiments/SharpMovement/) | RunSharpTrial.ps1 |
| [Tests](Tests/) | RunMovementTests.py, Windows/UE smoke scripts |

```powershell
python Scripts/Tests/RunMovementTests.py
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --help
.\Scripts\Experiments\C_ObserverSmoothing\RunRubberbandProcess.ps1 -DryRun
```

ABC는 `ABC.PlayDemo` 에디터 콘솔 명령으로 실행한다. 자동 실험 스크립트는 아직 없다. 분석 코드는 [Tools](../Tools/README.md) 참고. [실행 명령 모음](../docs/Guides/ExperimentCommands.md).


완료된 v3.1 Content 이전 도구는 현행 프로젝트에서 제거했다. 이전표와 manifest는 [Migration](../docs/Migration/)에 기록으로 보존하며, 이미 이전된 프로젝트에서 이전 도구를 다시 실행하지 않는다.
