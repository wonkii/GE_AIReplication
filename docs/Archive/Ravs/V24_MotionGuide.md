# RAVS v2.4 / R14 — Motion-Aware Recovery Budget

## 설치 / 실행
- v2.3이 적용된 프로젝트를 백업하고 Editor를 닫은 뒤 ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어쓴다.
- Development Editor x64 빌드. UE 5.8 전체 컴파일과 PIE는 이 패치 제작 환경에서 수행하지 못했다.
- PIE 미실행 상태의 Output Log에서 `Ravs.RunMotionNano` 실행. TX 1000/1200 ms, 180° turn, R13/R14 각각 3회 (12회, 기존 실측 기준 약 1분 54초 + PIE 준비/종료).
- 결과: `Saved/Experiments/LocalRubberbandRavsV24/<GUID>/` 전체 압축. status.txt, settings.txt, trial_metrics.csv, matrix_summary.csv, RAVS/{auto_events,samples,mover_rollbacks}.csv 포함.
- Nano 통과 후에만 `Ravs.RunMotionMicro` (R13/R14, 정상 180°, TX500 90°, BOTH500 180°, TX1200 180°, 각 3회, 24회, 약 4분).
- 최종 R14 후보 확인: `Ravs.RunMotionConfirm` (R0/R10/R12/R14, 정상 180°, TX250 180°, TX500 90°, BOTH500 180°, TX1000 180°, TX1200 180°, 각 3회, 72회, 약 11분 26초 + 준비/종료). R14가 실패하면 R13 또는 R12를 보존하고 기존 `Ravs.RunRecoveryConfirm` 등을 사용한다. 이 프로필은 R14 전용이며 자동 채택을 하지 않는다.
- 기존 명령의 비교군/프로필은 변경하지 않았다. `Ravs.PlayDemo`는 R14로 시작; 7=R12, 8=R13, 9=R14, [ / ] = R0~R14 순환. 손실 조작 T/R/Y/U/I, V 마커 유지.

## 알고리즘
R10 캐릭터 코어를 변경하지 않는다. R13의 카메라 수평 보정 감지(24cm), 180cm 카메라 상한, 1200cm/s 추가 복구 이동 제한, 기존 Spring Arm 및 Sphere Sweep 안전 검사 유지. R14는 Quintic 복구 중에만 기본 카메라 변위 B와 요청 복구 변위 M의 합을 고려한다.

- L = max(1600*dt, |B|), choose largest alpha in [0,1] with |B+alpha*M| <= L. Quadratic positive root; no extra acceleration of already-over-budget base movement in this frame. B and M are 2D world-space vectors. Opposing directions can use more of the recovery increment.
- Proposed increment is limited by recovery speed and offset ball before projection. Clipped step replans from actual applied increment with acceleration estimate clipped to 2000 cm/s² and remaining time >= 120ms. Initial target 350ms (not hard deadline); no hard terminal speed/acceleration/jerk guarantee. Small final snap also checked against full-frame budget.
- Fresh correction acceptance, collision resets, invalid dt resets are exceptions; there is no absolute final camera speed cap. When base alone is too fast recovery cannot worsen its magnitude, but cannot always reduce it. Long continuous motion may postpone convergence; no forced deadline was added to the camera branch. Character safety and collision priority unchanged. Rotation/Z remain unfiltered.
- `camera_budget_limited`, `camera_recovery_scale`, `camera_base_speed_cm_s`, `camera_final_budget_cm_s` appended to CSV. R14 camera settings recorded in settings.txt and ravs_camera_settings. Logged budget is effective (max target and base speed). Core uses CalcCamera dt, CSV analysis uses sample dt; compare only same-frame valid samples and allow time/rounding differences.

## 오프라인 탐색 (Trials_v2_3.zip, 12 trials / 10,797 samples)
Measured base_camera, visual, reported velocity and measured camera_correction_eligible, using sample dt. 144 R14 presets (6 speed budgets 1000/1200/1400/1600/1800/2000, 4 target times .35/.4/.5/.6, 3 replan accel 2000/6000/12000, 2 recovery speed 800/1200) + 4 ablations (exponential 150/180, quintic 150/180), 1776 replays total. Threshold 24 and R14 cap 180 fixed. Objective weights: peak .30, jerk .20, speed .20, accel .15, mean offset .075, active duration .075. Each metric divided by same-trial R13 replay. Repeat 1/2 train (8 runs), repeat 3 held-out metrics (4 runs; safety checks use all). Training per-trial peak <=1.15, speed <=1.10, jerk/accel <=1.20 of R13, all runs final <=.25 cm and max offset <=180cm. These are provisional screening criteria, not production guarantees. All 144 candidates passed; best score .974626 vs R13=1, so improvement modest.

Selected: cap 180, target .35s, max recovery speed 1200, budget 1600, replan acceleration estimate cap 2000. Holdout medians (two input runs per condition; both logged R12 and R13 bases):
|Condition|R13 peak / R14 (cm)|R13 speed / R14 (cm/s)|R13 active / R14 (s)|R13 mean offset / R14 (cm)|
|---|---:|---:|---:|---:|
|TX1000|14.50 / 14.46|1428.00 / 1450.96|.371 / .330|1.188 / 1.100|
|TX1200|18.93 / 18.50|1909.81 / 1600.00|.400 / .516|4.930 / 6.791|
At TX1200, P99 accel 134587 ->129690, jerk 29.543M ->26.934M. Higher mean offset and longer duration tradeoff. Active time = sum of sample dt with offset >.25 cm; not necessarily first-to-last episode span. No collision re-simulation or camera dt exact reconstruction. Training score modest; no normal/small/wall data in this archive. The four held-out rows are not statistically sufficient and the all-run safety gate uses them. Do not claim live R14 performance.

## Reproduce / test
From project root (C++17 compiler; Python pandas/numpy):
```
g++ -O2 -std=c++17 Tools/Ravs/test_v24.cpp -o test_v24
./test_v24
g++ -O2 -std=c++17 Tools/Ravs/replay_v24.cpp -o replay_v24
python Tools/Ravs/replay_v24.py /path/to/RAVS/samples.csv ./replay_v24 Tools/Ravs/results_v24
python Tools/Ravs/analyze_v24.py /path/to/run --out analysis_v24
```
On Windows use corresponding compiler/exe paths. Replay requires measured eligible column (v2.3+ R12/R13 logs); for screening use the supplied Nano data, not arbitrary old logs. Analysis supports old profiles and new V24 profiles. Paired by condition/repeat is ordinal matching, not deterministic identical network trace. Results files include full grid, ranking, selected trials, held-out ablation medians. C++ test passed profiles 1–12, frozen R12/R13 50k steps each, R14 50k variable dt steps (45,075 nonaccept recovery/idle checks, 4,295 budget-limited), 4 tick rates, R10/R14 character core parity 20k. Existing v2.3 Nano logs analyzed successfully by new script. Unreal compilation and actual R14 PIE not checked.

## Acceptance recommendation
Nano: look for TX1200 P99 speed reduction >=10%, peak no more than +5%, no pronounced jerk/accel degradation, both conditions final offset 0 and cap <=180, review longer offset duration and TX1000 regression. Compare base/final within same trial and condition medians, check speed limit events and peak frame; use R13 if little practical improvement. Micro checks normal/mid conditions; Confirm and manual tests check practical quality. These targets are proposals, not an automatic gate or final product criteria. Validate walls, enemies, jumps, camera rotation and aiming before production.
