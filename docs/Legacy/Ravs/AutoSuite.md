# RAVS v1.1 — 자동 PIE 실험 실행

## 설치와 실행
이 패치는 이미 빌드에 성공한 RAVS v1 프로젝트에 적용하는 증분 패치입니다. 기존 파일을 백업하고 ZIP의 Source 폴더를 프로젝트 루트에 덮어씁니다. UE Editor를 종료한 상태에서 Development_Editor x64 전체 빌드 후 Editor를 실행합니다. 현재 PIE가 없는 상태에서 Output Log의 명령 입력줄에 `Ravs.RunSuite` 를 입력합니다. 다른 맵에 저장되지 않은 변경이 있으면 UE의 저장 확인에 응답해야 합니다. 일반 PIE에는 자동 시작하지 않으며 기존 G/L 수동 모드는 유지됩니다.

명령은 `/Game/SCB/LocalRubberband/Lv_LocalRubberbandCompare`를 열고 임시 PIE 설정(클라이언트 1, 전용 서버, 단일 프로세스, 외부 PIE 네트워크 에뮬레이션 OFF)을 생성합니다. NP 설정은 Fixed 60Hz, smoothing ON, input send count 6, fault limit 6으로 메모리에서 지정하고, 실제 client/server world 설정을 검증합니다. `t.MaxFPS=120`은 상한이지 실제 FPS 보장이 아닙니다. 기존 로그의 `np.DisableSmoothing`은 미등록(-1)이므로 선택 항목으로 취급합니다. 등록된 경우에만 0으로 지정합니다. RAVS CVar는 threshold 12, max offset 180, max gap 220, time scale 1, deadline .65, accel 12000. R6 기존 배율은 그대로 유지합니다. 영구 config를 수정하지 않고, 정상 PIE 종료 시 기존 NP/CVar 값을 복구하도록 설계했습니다.

## 자동 순서
1. 실제 월드 구성, 로컬 autonomous pawn 및 서버 counterpart, 입력 매핑 확인(최대 45초, 2초 안정화). PIE client가 시작되지 않으면 90초 watchdog.
2. 기존 G 실험 18회: 6조건 × 3반복, R0 + Visual Camera. 기존 자동 pawn 생성·이동·fault schedule·로그 검증을 재사용합니다.
3. Baseline gate: 각 시행의 2.4~5.5초 카메라 수평 변위, 30개 이상 유효 샘플, 유효율 >=90%, 평균 dt 5~16.7ms. 6조건 각각 3개, 최대 변위 중앙값이 이전 동일 설정 중앙값의 0.25~4배 이내, 정상 조건 3회 모두 rollback=0, fault 조건은 median rollback>0. 엄격한 재현성/동등성 검정이 아니라 실패한 실험을 걸러내기 위한 임시 screening 기준입니다. 실패 시 560회는 시작하지 않습니다.
4. 기존 L 실험 560회(7모드 × 16조건 × 5반복). 동일 trial quality 검사, 기존 schedule/CSV/network 오류 검사 유지. 기존 모드 및 알고리즘은 수정하지 않습니다.
5. 112개 모드/조건 그룹에 대해 5개씩 완료 확인, R0 대비 최대 camera XY 변위 중앙값 감소율 요약 생성, 자동 PIE 종료 요청. 실패/사용자 중단에도 로그 유지, status 기록. Stop PIE로 언제든 중단 가능합니다. 중단 후 자동 재개 없음.

총 578회, 실제 시행 시간만 72분 15초, 각 시행 준비 최소 2초 포함 시 약 91분 31초 이상(로딩·저장 추가). 충분한 디스크 공간 확보, 렌더링 창을 최소화하거나 다른 작업으로 부하를 주지 말 것. 실험 중 키보드·마우스 조작 금지.

## 결과
`Saved/Experiments/LocalRubberbandRavsSuite/<GUID>/` 전체를 압축해 전달합니다.
- `status.txt`: running/complete/stopped 및 종료 사유
- `settings.txt`: 요청 설정 및 선택 CVar 존재 여부 (실제 NP 설정은 각 trial의 diag_settings에 기록)
- `trial_metrics.csv`: 시행별 camera peak, sampling interval, valid samples, rollback
- `baseline_gate.csv`: 조건별 기준 검사 결과
- `matrix_summary.csv`: 112개 그룹의 camera peak median 및 R0 대비 감소율(전체 완료 시)
- `Baseline/`, `RAVS/`: 기존 auto_events.csv, samples.csv, mover_rollbacks.csv, simulation_ticks.csv, diagnostic_phases.csv

상세 분석(기존 RAVS v1의 Tools/Ravs/analyze_live.py, numpy/pandas 필요):
```
python Tools/Ravs/analyze_live.py Saved/Experiments/LocalRubberbandRavsSuite/<GUID>/RAVS
```
자동 요약은 최대 camera 변위 기준입니다. 상세 속도/가속도/jerk/offset 및 paired 분석은 위 스크립트 또는 로그 전달로 진행합니다. 자동 파라미터 변경은 하지 않습니다.

## 검증과 한계
- 기존 ON+Visual 실험 CSV(18회)에 gate를 독립 Python 계산으로 적용하여 6/6 조건 통과 확인. `baseline_gate_replay_check.csv`는 새 PIE 결과가 아닌 원본 로그의 재검사입니다.
- 원본 matrix plan을 독립 C++17로 컴파일하여 18+560회, 각 모드/조건 5회 검증.
- UE 5.8 API 문서 확인 및 기존 source 기준 상태 전이 검토. 이 환경에 UE Editor/UBT가 없어 이번 증분 C++의 실제 컴파일 및 PIE 실행은 미검증입니다. 기존 v1의 빌드 성공은 이번 패치까지 검증한 것은 아닙니다.
- 실험 창의 시각적 애니메이션/마우스 반응/벽·Enemy·전투 및 입력 지연의 주관적 검증은 자동화하지 않았습니다. FPS 변화는 최대 변위 비교에 영향을 줍니다. gate가 실패해도 알고리즘이 나쁘다는 뜻은 아닙니다. 전체 log를 분석해야 합니다.
- UE 크래시/강제 종료는 종료 handler가 실행되지 않을 수 있습니다. status=running이면 미완료로 취급. 자동 재시도 및 resume 없음. 일반 수동 G/L은 기존 저장 경로 사용.
