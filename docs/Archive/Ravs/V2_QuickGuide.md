# RAVS v2 — focused experiments and constraint-aware candidates

## 적용
v1.2.1 핫픽스가 적용된 UE 5.8 GE_AIReplication 프로젝트를 백업하고 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓴다. 에디터 종료 후 Development Editor x64 빌드. 엔진 소스 변경 없음. 기존 프로젝트의 LocalRubberbandMatrixPlan.h 등은 유지한다.

## 실행
PIE를 시작하지 않은 상태에서 Output Log에 한 명령만 입력한다.

- `Ravs.RunFast`: R0/R6/R10 × 6조건 × 3회 = 54회. 약 9~11분 예상.
- `Ravs.RunDetail`: R0/R6/R7/R8/R9/R10 × 6조건 × 5회 = 180회. 약 29~35분 예상.
- `Ravs.RunSuite`: 기존 18+560회 전체 실험 유지 (R0~R6).
- `Ravs.PlayDemo`: R10으로 시작. 3=R0, 4=R3, 5=R6, 6=R10, [/] R0~R10 순환. T/R/Y/U/I/V는 v1.2와 동일.

첫 검증은 RunFast만 실행한다. Fast/Detail은 기존 18회 기준 재현을 생략하나 동일 세션 내 R0를 측정한다. 정상 180도 조건의 롤백은 0회여야 한다. 모든 시행의 설정 확인, 신선한 Pawn, 이동 검사, 네트워크 손실 주입/복원, 콜백 수와 유효 샘플/시간 간격 검사는 유지한다. 기존 120 FPS 상한, 60Hz 시뮬레이션, 손실 시점 2.5초, 전환 2.55초, 입력 해제 5.5초, 종료 7.5초 및 준비 2초 유지. TimeDilation/배속 미사용. 실험 중 입력하지 않는다. Stop PIE로 중단 가능, 자동 재개는 없다.

6조건: N0_A180, TX0250_A180, TX0500_A090, BOTH0500_A180, TX1000_A180, TX1200_A180. 매 반복마다 조건 순서 및 모드 순환 순서를 바꾼다. 빠른 모드는 스크리닝일 뿐 통계적 우월성 검증이 아니다. 1500ms, RX, 직진/45/135도, 벽/점프/전투는 후속 검증에 포함할 필요가 있다. v2 상세는 6개 핵심 조건의 기능별 분석용이고 기존 전체 16조건과 동일하지 않다.

## 모드
R0~R6 코어 보존. R7: 누적 오프셋이 상한에 접근할 때 새 요청을 soft saturation, 최종 hard cap 유지. R8: 이동 의도 평행/수직 오프셋에 개별 감쇠(기본 수직 시간배율 1.25). R9: 제한 시간 직전 250ms 이하 구간에서 finite-time 수렴 목표를 점진적으로 적용, 확장/overshoot 억제. 마지막 안전 리셋 유지. R10: 탐색 후보(기본 threshold 12cm, maxOffset 180cm, maxGap 220cm, timeScale 1.5, lateralScale 0.5, softStart 0.75, deadline .65s, accel 24000cm/s², maxSpeed 1800cm/s). R6 기본 timeScale 1.25, accel 24000. CVar 기본값에서 preset 배율 적용. R7~R9는 R6 시간 배율/가속도 유지. 추가 수평 보정만 대상으로 하며 충돌 안전 검사는 그대로 유지한다. 가속도·속도 제한은 안전 우선 분기에서 우회될 수 있으며 보장된 최댓값이 아니다. 큰 순간 보정이나 deadline에서 snap이 여전히 가능하다.

## 로그 및 분석
Fast/Detail: `Saved/Experiments/LocalRubberbandRavsV2/<GUID>/` 전체를 전달. status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/{auto_events.csv,samples.csv,mover_rollbacks.csv}. 내부 진단 및 매 시뮬레이션 틱 CSV는 생략하고 콜백 수는 유지한다. 실제 플레이 샘플은 기존 수준으로 수집. 정확한 내부 상태 원인 분석에는 기존 상세 진단 또는 추가 코드가 필요하다.

```
python Tools/Ravs/analyze_v2.py "Saved/Experiments/LocalRubberbandRavsV2/<GUID>/RAVS"
```

numpy/pandas 필요. 완료 시행만 분석, 모드/조건별 중앙값 및 R6 대비 변화율과 coverage를 생성. 실험 자체는 Python 없이 실행 및 저장 가능.

## 오프라인 재생 (선택)
원본 Trials.zip의 RAVS/samples.csv 중 R0 6조건×5반복(30회)으로 카메라 XY에 추가 오프셋을 합산한 근사. 충돌, 실제 카메라 및 애니메이션을 재시뮬레이션하지 않는다. 108개 후보 ×30회, R0/R6/R7/R8/R9 별도 재생. 선정용 반복 1~3에서 점수=0.65*peak/R0peak+0.25*jerk/R0jerk+0.10*offset/180, 심각한 세 조건의 중앙 peak가 R6의 1.2배 이내인 후보 중 최저 점수 선정. 기준을 탐색 도중 추가했으므로 반복 4~5는 탐색적 재확인이지 독립 검증이 아니다. 결과: R10은 R6보다 일부 조건에서 양호하지만 TX1000 등에서 악화. 따라서 기본 후보일 뿐 확정하지 않는다.

```
g++ -std=c++17 -O2 Tools/Ravs/replay_v2.cpp -o replay_v2
./replay_v2
python Tools/Ravs/replay_v2_search.py Trials.zip ./replay_v2 --out replay_results
```

## 검증 및 제한
C++ 독립 테스트: R7~R10×30/60/120/240Hz, 정상 이동 무개입, 연속 롤백 오프셋 제한, 수렴/잠금 해제, native gap 예산, 54/180 조합 균형. R0~R6 변경 전후 합성 14,000 스텝 일치. 이전 560회 분석 스크립트 검증. UE 5.8 빌드/PIE는 현 환경에서 실행하지 못했으므로 신규 코드의 통합 검증이 필요하다. 시간은 기존 로그 중앙값 (7.504+2.031초)*시행수로 계산한 추정치. 로그 경량화의 시간 효과는 미측정. 수동 전환 시 기존 대기/잔여 오프셋 제한 유지.
