# RAVS v2.1 — R11 / Micro Experiment

## 적용
- v2 (`RAVS_v2_fast_suite.zip`) 적용 상태의 GE_AIReplication을 백업합니다.
- Editor 종료 후 이 패치의 Source, Tools, docs 폴더를 프로젝트 루트에 덮어씁니다. 5개 Source 파일을 교체합니다. UE 5.8 Development Editor x64 전체 빌드.
- PIE가 시작되지 않은 상태에서 Output Log 명령: `Ravs.RunMicro`.
- R10/R11 × N0_A180, TX0250_A180, TX0500_A090, TX1200_A180 × 3회 = 24회. 각 시행 7.5초, 준비 약 2초. 기존 실측 514.638초/54 × 24 = 228.73초(3분49초); 시작/종료 별도. 실제 신규 엔진 시간 미검증.
- 기존 RAVS suite 설정 자동 적용, 경량 로그, 교차 순서, 완료 후 PIE 종료/설정 복원 경로 재사용. 정상 통신의 롤백 검사 및 표본 검사 유지.
- 결과: Saved/Experiments/LocalRubberbandRavsV21/<GUID>/ (status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/auto_events.csv, samples.csv, mover_rollbacks.csv). GUID 폴더 전체를 압축. Micro matrix_summary는 R10 기준.
- `Ravs.RunConfirm`은 R0/R10/R11 × 기존 6조건 × 3 = 54회 (약 9분). Micro 성공 이후에만 실행. 기존 RunFast(54, R0/6/10), RunDetail(180, R0/6/7/8/9/10), RunSuite(578)는 유지. RunDetail은 R11 기능별 비교가 아님.
- `Ravs.PlayDemo` 시작 모드 R11. 6키 R10, 그 상태에서 ] 키 R11, [ 키 R10. 3키 R0, 5키 R6. T 손실, R 자동, Y 방향, U/I 기간, V 위치 마커. 기존 모드 전환 안전조건 유지.

## R11 (R10 독립 보존)
- 최근 롤백의 지수 감쇠 누적량(0.10s), 잔차 방향 일관성(0.06s)을 이용해 12→10cm 가변 검출 임계값. 기존 정상 이동량×1.25 하한과 롤백 120ms gate 유지. 롤백이 없으면 개입하지 않음.
- 보정 규모=max(episode 최대 native-root 수평 gap, 1.5×잔차 크기). 규모 30~130cm에서 smoothstep으로 35~180cm 오프셋 예산 확대. 에피소드 중 예산이 축소되어 생기는 튐 방지. 작은 규모 수렴시간 배율 0.8에서 큰 규모 1로 증가(기본 R10 1.5배 적용 후).
- 심각도에 따라 soft-limit 시작 비율 .75→.98. 높은 심각도에서 오프셋 수용 여유를 더 활용. 잔여거리·속도·가속도에 따른 deadline reserve 적용. 650ms deadline, 180cm 추가 상한 및 max(220cm, native gap) 총 수평 gap 정책 유지. 최종 안전 제한·충돌 실패 시 오프셋 즉시 제거 가능, 절대적 가속도 보장 아님. 수평 presentation만 수정.
- `samples.csv` 끝에 `ravs_effective_threshold_cm`, `ravs_episode_budget_cm` 추가 (R11 외 NA). `ravs_v21_settings` 이벤트와 settings.txt에 preset 기록. R11 추가 상수는 RavsCore.h에서 조정; 신규 CVar 아님.

## 오프라인 검증과 한계
최신 v2 Fast Trials.zip의 R0 18회 로그로 36개 후보×18회=648회 재생. 앞 2회/조건을 선정, 3번째 1회/조건을 확인. 별도 R0/R10 재생 36회. 선정 점수는 조건별 동일 가중치, peak 50%, jerk 20%, accel 15%, extra offset 15%. 필터: 심각 3조건 peak R10 대비 1.15배 이하, TX250 offset 30cm 이하, 90도 peak 1.05배 이하(선정 데이터). 12개 후보 통과, 최저 점수 (floor=10, small budget=35, severe soft start=.98, small time=.8). heldout 90도 최대 이동량 9.32→9.32cm, 수용 보정 0→10, jerk +14.7%. TX250 peak 6.10→6.31cm, extra 26.58→25.70cm; TX1200 peak 108.30→108.30cm. BOTH500 peak 12.33→9.94cm, TX1000 44.27→42.48cm. R11은 아직 최종 개선으로 확정할 수 없음. 재생은 R0 카메라 XY+추가 오프셋으로 근사하며 실제 UE tick/collision/camera를 재현하지 않음. 단일 holdout 반복이라 통계 검정 불가. 실제 Micro로 검증.

## 재현
프로젝트 루트에서 C++17 컴파일러로 `g++ -std=c++17 -O2 Tools/Ravs/replay_v21.cpp -o replay_v21` 실행. 인자 없이 실행하면 합성 및 계획 테스트. `python Tools/Ravs/replay_v21_search.py Trials.zip ./replay_v21 Tools/Ravs/results_v21` (numpy, pandas). 기존 ZIP 내부 RAVS/samples.csv 구조 사용.
실제 새 결과: `python Tools/Ravs/analyze_v21.py "Saved/Experiments/LocalRubberbandRavsV21/<GUID>/RAVS"`.
- 2.4~5.5초 수평 이동, 실제 dt 이용; sampling/coverage, median, gap, acceleration, jerk, final offset 확인.
- Micro에는 R0가 없으며 R10 상대 비교. 90도에서 accepted 증가만으로 성공이라 판정하지 않음. peak/jerk/gap 악화, 250ms 과보정, 1200ms 최악 시행 확인. 목표: 정상 보정 0, 최대 추가 180 이하, 최종 0, 90도 peak 8cm 이하, 250ms extra 25cm 이하, 1200ms peak 90cm 이하(연구 목표이지 달성 보장 아님).

## 검증 상태
UE 독립 C++ 합성 테스트 20 mode/rate 조합, 계획 54/180/24/54 검증. 기존 R0~R10의 기존 출력 필드 22000스텝 동일. R11 임의 입력 16000스텝에서 수평 gap/offset/episode budget 제한 확인. 새 분석기는 기존 54회 로그와 별도의 24회 합성 파서 fixture로 검증. 신규 UE 빌드 및 실제 PIE는 미검증. 3회 반복은 스크리닝이며 충돌/전투/점프 및 통계적 성능 증명은 별도.
