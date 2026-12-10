# RAVS v2.4.2 — 최종 평지 종합 검증

## 설치와 실행
기존 v2.4 패치가 적용된 프로젝트 전용 증분 패치입니다. 프로젝트 백업 후 Unreal Editor를 종료하고 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓰세요. Development Editor x64 빌드 후 PIE 미실행 상태에서 Output Log에 다음을 입력합니다.

```
Ravs.RunFinalConfirm
```

새 프로필 13은 R0/R10/R12/R13/R14 비교용입니다. 기존 `Ravs.RunMotionConfirm` (72회), `Ravs.RunMotionNano`, `Ravs.RunMotionMicro`, 기타 실험 및 수동 플레이 명령은 그대로 유지됩니다. 기존 자동 설정(PIE client 1 + dedicated server, single process, Fixed Tick 60Hz, Mover smoothing ON, Visual Camera, 최대 FPS 120, 자체 손실 주입)과 시행 시간(7.5초, 손실 2.5초부터, 방향전환 2.55초, 입력 종료 5.5초)을 재사용합니다. 게임 배속, 알고리즘 또는 맵 변경은 없습니다.

## 실험 매트릭스
|조건|R0|R10|R12|R13|R14|
|---|---:|---:|---:|---:|---:|
|정상 통신 180°|3|3|3|3|3|
|TX 250ms 180°|3|3|3|3|3|
|TX 500ms 90°|3|3|3|3|3|
|BOTH 500ms 180°|3|3|3|3|3|
|TX 1000ms 180°|3|3|3|3|3|
|TX 1200ms 180°|3|3|3|3|3|

5개 알고리즘 × 6개 조건 × 3회 = 90회. 기존 실측 시행당 약 9.53초 기준 14분 18초 + PIE 시작/종료 및 preflight 시간. 한 조건을 한 블록으로 5개 모드를 실행하고, 반복마다 조건 시작점과 모드 순서를 순환합니다. 각 조건에서 각 모드가 서로 다른 세 순서 위치를 차지합니다. 이는 고정 순서 편향을 줄이는 방식이지 무작위화나 완전한 순서 균형화는 아닙니다. 실제 일정은 Tools/Ravs/final_schedule.csv에 포함됩니다.

## 로그 및 완료 판정
`Saved/Experiments/LocalRubberbandRavsFinal/<GUID>/` 전체를 압축하여 전달하세요.
- status.txt: status=complete, reason=focused_trials_complete
- settings.txt: profile=13(키 이름 focused_profile), planned_trials=90 및 조건/모드/반복/설정 기록
- trial_metrics.csv: 90개 완료 시행
- matrix_summary.csv: 30개 조합의 3회 중앙값 및 R0 기준 최대 카메라 이동량 감소율
- RAVS/auto_events.csv, samples.csv, mover_rollbacks.csv: 기존 경량 로그. run_start detail은 RAVS_FINAL_90x7.5s

기존 런타임 검증(설정, 정상 통신 롤백 없음, 샘플링, 파일 기록, 각 조합 3회 완료)을 재사용합니다. 실패/취소 시 로그를 보존하지만 자동 이어하기는 없습니다. 실험 완료는 성능 우수 또는 제품 안전성 보장을 의미하지 않습니다.

## 분석
Python numpy/pandas가 설치된 환경에서 프로젝트 루트 기준:
```
python Tools/Ravs/analyze_final.py "<GUID 폴더>" --out analysis_final
```
기존 분석의 2.4~5.5초 수평 위치 기반 측정 정의를 유지합니다. 신규 프로필은 정확한 시행 순서, 조건 라벨, 완료 이벤트 수 및 status.txt까지 확인합니다. 불완전한 90회 실행은 부분 분석을 남기더라도 종료코드 오류로 표시합니다. R0 기준 `comparison_vs_R0.csv`, R14 대 R13 직접 비교 `R14_vs_R13.csv`, `dispersion.csv`, `coverage_status.txt`, `expected_schedule.csv` 및 기존 live_trials/live_medians/live_paired/coverage/peak_frame_diagnostics를 생성합니다. 비교율은 양수=감소이며 기준이 0이면 정의되지 않습니다. 반복 번호 비교는 순서상 대응이며 동일한 네트워크 트레이스를 뜻하지 않습니다.

## 검증 및 한계
- 변경 소스는 RavsFocusedPlan.h, LocalRubberbandComparisonSubsystem.cpp/.h(주석 포함) 3개입니다. R0~R14 코어 및 Pawn 파일은 패치에 포함하지 않아 기존 파일을 그대로 사용합니다.
- C++17 일정 테스트: 기존 1~12 프로필 588개 슬롯 동일, 새 프로필 90개 슬롯, 30개 셀 각각 3회, 실제 MatrixPlan의 6개 조건의 손실 방향/시간/각도 확인, 각 셀 모드 순서 위치 3종 확인.
- 실제 v2.4 Micro 24회 로그를 새 분석기로 재분석하여 coverage valid=True 확인. 90회 테스트는 기존 샘플을 복제하고 조건 라벨을 바꾼 합성 fixture로 분석 경로만 검증했습니다. 합성 지표는 성능 결과가 아닙니다. 1회 완료 이벤트 누락 시 오류 검출 확인.
- UE 5.8 전체 빌드 및 새 90회 PIE 실측은 제작 환경에서 실행하지 못했습니다. 사용자가 빌드/실행 후 확인해야 합니다.
- 조건당 3회는 빠른 종합 비교이며 통계적 유의성이나 최악 상황 보장에 충분하지 않습니다. P99 미분은 샘플 dt와 위치 기록 정밀도에 영향을 받습니다. 정상/중간/심각 조건, 오프셋·수렴 시간·속도·Jerk·안전 제한을 함께 검토하고 R13/R14 중 후보를 선정합니다. 장애물/Enemy/전투/조준/플레이어 체감은 별도 검증 대상입니다.

일정 테스트 재실행(프로젝트의 기존 LocalRubberbandMatrixPlan.h 필요):
```
g++ -std=c++17 -O2 Tools/Ravs/test_final_plan.cpp -o test_final_plan
./test_final_plan
```
