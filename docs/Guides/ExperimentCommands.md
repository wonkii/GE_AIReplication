# 실험 명령 모음

콘솔 명령은 v2와 동일하며 외부 실행 경로만 v3에서 변경되었다. 아래 명령은 실제 UE 실행 검증 전의 진입점이다.

| 실험 | 맵 / 실행 환경 | 명령 |
|---|---|---|
| A | `/Game/Research/StateSync/Maps/Lv_Jang`, Play As Client 2, owner 콘솔 | `SprintTrial.TapCompare 1` |
| A+C | 같은 맵, 단일 프로세스 PIE | `rb.SprintTrials 2` 이후 `SprintTrial.TapCompare 1` |
| B | PIE 종료, 에디터 Output Log | `Ravs.PlayDemo` |
| C | `/Game/Research/ObserverSmoothing/Maps/Lv_ObserverSmoothing`, Client 2 단일 프로세스, 이동 클라이언트 | `rb.Batch 1 J100-300 2,3t:g7.6 0.06` |
| ABC | PIE 종료, 에디터 Output Log | `ABC.PlayDemo` |

`rb.SprintTrials 0`은 기존 A, 1은 고정 시간, 2는 Ada-T. B와 ABC의 M은 RAVS+AMR 묶음 전환이다. ABC의 A는 상시 ON이고 C는 관찰자 K로 전환. A/B/C 독립 8조합 자동 실험은 미구현.

## 외부 실행 (프로젝트 루트)

```powershell
.\Scripts\Experiments\A_StateSync\RunSprintCostTrial.ps1 -DryRun
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --help
python Scripts/Experiments/B_OwnerRecovery/run_tx_parallel.py --help
.\Scripts\Experiments\C_ObserverSmoothing\RunRubberbandProcess.ps1 -DryRun
.\Scripts\Experiments\SharpMovement\RunSharpTrial.ps1 -Mode Default -DryRun
python Scripts/Tests/RunMovementTests.py
```

DryRun도 결과 디렉터리를 만들 수 있다. 실제 실행의 editor 경로, 반복 횟수, OBS 설정은 해당 param과 연구 문서를 확인한다. [A](../Research/A_StateSync/README.md) · [B](../Research/B_OwnerRecovery/README.md) · [C](../Research/C_ObserverSmoothing/README.md) · [ABC](../Research/ABC_Integration/README.md).
