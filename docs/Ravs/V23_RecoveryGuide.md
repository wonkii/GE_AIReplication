# RAVS v2.3 — R13 / Camera Nano

## 적용
- v2.2 적용 프로젝트를 백업하고 Editor를 종료합니다. ZIP의 Source, Tools, docs를 프로젝트 루트에 덮어씁니다. 엔진 소스 수정 불필요.
- Development Editor x64 빌드 후 Editor Output Log (PIE 미실행 상태)에서 `Ravs.RunCameraNano` 실행.
- 12회: TX 1000/1200ms · 180°, R12/R13, 각 3회. 기존 7.5초 trial + 약 2.03초 준비 유지. 예상 약 114초 + PIE 시작/종료. 교차 배치.
- `Saved/Experiments/LocalRubberbandRavsV23/<GUID>/` 전체를 압축하여 분석에 사용. status.txt가 complete인지 확인.

## 명령어
| 명령어 | 구성 |
|---|---|
| Ravs.RunCameraNano | R12/R13 × TX1000/TX1200 × 3 = 12 |
| Ravs.RunRecoveryMicro | R12/R13 × 정상, TX500/90°, BOTH500/180°, TX1200/180° × 3 = 24 |
| Ravs.RunRecoveryConfirm | R0/R12/R13 × 기존 6조건 × 3 = 54 |
| Ravs.PlayDemo | 수동 R13 시작, 7 R12, 8 R13, [/] 순환 0~13, 기존 T/R/Y/U/I/V 유지 |
| Ravs.RunCameraMicro / Ravs.RunCameraConfirm | 기존 R10/R12 실험 유지 |
| Ravs.RunMicro / Ravs.RunConfirm / Ravs.RunFast / Ravs.RunDetail / Ravs.RunSuite | 기존 비교군 유지 |

## 알고리즘
R13은 R10 캐릭터 보정 및 R12의 카메라 감지/충돌 처리 유지. 카메라 수평 오프셋만 변경.
- R12: threshold 24 cm, cap 150 cm, 95% settle 0.4 s, decay speed 1200 cm/s.
- R13: threshold 24 cm, cap 180 cm (실험 후보), quintic nominal duration 0.4 s, recovery step speed target 1200 cm/s. Duration >= 1.875*|offset|/maxSpeed. 새 보정에서 현재 rate/acceleration을 초기조건으로 재계획. 상한 투영/충돌 차단/속도 클램프에서는 연속성을 보장하지 않음. 0.25cm 미만과 rate 5cm/s 미만에서 snap, 종료 상태 0.
- 복구 이동 속도 제한은 최종 카메라 속도 제한이 아님. 수평만 적용, 회전 및 Z 그대로. 180cm 상한은 150cm 기존 설정 대비 30cm 추가 허용이며 실제 게임 안전성은 미확정.
- Critically damped spring 구현도 코어/재생에 포함, 현재 PIE R13은 quintic만 사용.
- 기존 R12는 동일한 입력에서 기존 코어와 출력 동일성 50,000스텝 확인. R10/R13 캐릭터 코어 20,000스텝 동일성 확인. 실제 엔진 빌드/실행 미검증.

## 로그
기존 모든 샘플 필드 유지, 추가: camera_recovery_rate_x/y, camera_recovery_accel_x/y, camera_recovery_age_s, camera_recovery_duration_s, camera_correction_eligible. R12는 복구 미분 상태가 없으므로 NA. R13 rate/accel은 계획 궤적 상태이며, 최종 카메라 실측 속도/가속도 아님. ravs_camera_settings 이벤트에 실제 카메라 설정 기록. 기존 camera_calc_frame/sample_engine_frame과 base_camera 및 camera_ravs_offset 유지.

## Offline replay
C++17 (g++/clang++ 또는 호환 툴체인), Python 3 + numpy/pandas 필요. 아래 예시는 프로젝트 루트에서 bash 기준.
```
g++ -std=c++17 -O2 Tools/Ravs/replay_v23.cpp -o replay_v23
./replay_v23
g++ -std=c++17 -O2 Tools/Ravs/test_v23_stress.cpp -o test_v23_stress
./test_v23_stress
python Tools/Ravs/replay_v23.py path/to/RAVS/samples.csv ./replay_v23 path/to/replay_results
python Tools/Ravs/analyze_v23.py path/to/GUID --out path/to/live_analysis
```
24회 R10/R12 기반 카메라 로그 21,596개 샘플의 동일 입력 비교: recovery 3 × threshold 3 × cap 5 × duration 4 × speed 4 = 720조합, 17,280 trial replays. 이전 R12는 실제 camera eligibility가 기록되지 않아 최근 rollback 및 safety flags로 추정. 회전/충돌/엔진 실행 재현 아님. TX1200만 실제 카메라 보정 발생하는 조건이었고 TX1000 신규 검증 필요.
- 첫 두 반복(R10/R12 각각) severe 로그 4회에서 평균 상대 점수: peak 30%, jerk 20%, speed 20%, accel 15%, mean offset 7.5%, active duration 7.5%. 전체 24회의 safety/quiet gate 사용. train severe 개별 peak ratio <=1.15, speed <=1.10. R12 대비 1보다 낮은 점수 선호. 새 복구 후보 최상위 0.852283. 마지막 반복 2회의 severe 지표는 랭킹에서 제외했지만 safety gate에 포함. 완전히 독립된 검증 아님.
- results_v23/grid_trials.csv (모든 조합), ranking.csv, selected_trials.csv, preset_comparison.csv. 동일 150cm 비교와 cap만 180cm인 비교로 효과 구분. 재생 모델에서 180cm quintic 선택. 복구 오프셋 평균값은 증가하므로 체감과 거리 안전 검증 필수.
- 2.4~5.5s 구간에서 수평 peak/P99 speed, accel, jerk 계산. active_s는 전체 offset >0.25cm 샘플 시간 합, mean_offset는 시간 가중 평균. 데이터 미분은 프레임 간격과 정밀도에 민감.

## 다음 판단 기준 (제안)
- Nano: R13 vs R12 peak 감소 또는 유지, P99 speed 감소 목표 10%, accel/jerk 악화 방지, cap <=180cm, 최종 잔여 0, camera calculation frame 일치, 같은 시행 base vs final도 비교. Nano는 새 설정이 심각한 손실에서 유망한지 선별할 뿐임.
- Nano 통과 후 RecoveryMicro (정상/90°/BOTH 회귀), 필요하면 RecoveryConfirm. 이후 수동 7/8 비교, 카메라 회전, 벽/Enemy/조준/전투 검증. 180cm에서 화면 상대 거리 증가 및 collision reset으로 인한 튐 가능. 기존 150cm 상한 후보도 오프라인 결과로 비교 가능.
- 실제 플레이어 체감 및 UE 5.8 전체 빌드는 아직 검증되지 않음. C++ core와 분석 스크립트만 테스트 완료.
