# RAVS v2.2 (R12) — Independent Camera Stabilization

## 설치 및 실행
기존 v2.1이 적용된 GE_AIReplication 프로젝트를 백업하고 ZIP의 Source, Tools, docs를 루트에 덮어씁니다. UE Editor 종료 상태에서 Development Editor x64 전체 빌드. Editor를 열고 PIE 시작 전 Output Log에 `Ravs.RunCameraMicro` 입력. 기존 `Ravs.RunMicro`는 R10/R11 비교를 보존합니다.

- `Ravs.RunCameraMicro`: R10/R12, 정상 180°, TX 500ms 90°, BOTH 500ms 180°, TX 1200ms 180°, 조건별 3회, 24회. 예상 약 3분 49초 (기존 실측 시행 시간 기준), 시작/종료 별도. 설정 및 PIE 실행/종료 자동.
- `Ravs.RunCameraConfirm`: R0/R10/R12, 기존 집중 6조건, 3회, 54회. Micro 통과 후만 사용.
- `Ravs.PlayDemo`: R12 기본. 3=R0, 4=R3, 5=R6, 6=R10, 7=R12, [/] 순환 R0~R12. T 즉시 손실, R 자동 손실, Y TX/RX/BOTH, U/I 지속 시간, V 마커. 모드 전환은 캐릭터 및 카메라 오프셋 수렴 후 가능.
- 기존 RunSuite, RunFast, RunDetail, RunMicro, RunConfirm 유지.

## 알고리즘
R12 캐릭터 코어는 R10과 같은 stepV2 경로와 파라미터를 사용. 기존 서버 권위, Capsule, Mesh/Native Visual, Spring Arm 계층 유지. Pawn::CalcCamera가 Super::CalcCamera에서 기본 POV를 구한 다음 로컬 Autonomous Proxy R12의 최종 POV Location에만 XY 오프셋을 더함. 카메라 회전, FOV 및 Z는 변경하지 않음. 프레임당 한 번 코어 상태 갱신.

정상 이동 예상량은 이전·현재 속도의 사다리꼴 적분. 화면용 캐릭터 위치의 잔여 변위가 24cm를 초과하고 최근 롤백(120ms) 또는 캐릭터 안전/강제 수렴/충돌 제한이 있을 때, 기본 카메라 위치 변화에 실제로 반영된 같은 방향 성분만 상쇄. 추가 카메라 오프셋의 크기를 150cm로 제한. 새 보정이 없는 프레임에 지수 감쇠 (95% 수렴 목표 0.40초, 최대 감쇠 이동 속도 1200cm/s, 잔여 0.25cm 미만은 0). 새 보정 프레임에는 바로 감쇠하지 않음. 이 시간은 단일 보정의 목표이지 연속 보정의 절대 종료 보장이 아님. 캐릭터 상한 180cm, 총 위치 차이 정책 220cm/기존 native gap 유지.

카메라 충돌 시 기존 Spring Arm collision fix 적용 여부를 우선 검사. 추가 위치까지의 기본 카메라 경로 및 arm origin 경로에 sphere sweep(ProbeChannel, 최소 반경 5cm)을 수행. 충돌 시 추가 offset 제거, 원래 POV 사용. 이런 강제 제거는 새로운 위치 튐을 발생시킬 수 있음. 카메라 상대 거리, 가시성, 조준/카메라 기반 trace의 변화 가능성이 있으므로 실제 게임에서 검증 필요. 캐릭터 러버밴딩 자체는 R10과 동일하며 이 버전의 주요 개선 대상은 화면 이동.

## 검증 및 재생
Linux g++ C++17 독립 테스트: 30/60/120/240Hz 정상 입력 무개입, 큰 보정 상쇄, 상한, 수렴, 이미 기본 카메라에서 상쇄된 보정 무개입, 충돌 시 오프셋 제거 상태; 6가지 실험 계획 조합 수 및 R10/R12 20,000 스텝 출력 동일성; 이전 R0~R11 24,000스텝 출력 동일성 별도 확인. UE 전체 컴파일 및 실제 PIE는 아직 미검증.

```
g++ -std=c++17 -O2 Tools/Ravs/replay_v22.cpp -o replay_v22
./replay_v22
python Tools/Ravs/replay_v22.py <old_RAVS/samples.csv> ./replay_v22 <output-dir>
```
기존 Micro R10 12회 로그 재생, 27개 조합(임계값 24/36/60cm, 상한 100/150/180cm, 수렴 .3/.4/.5초), 총 324회 재생. 초기 preset 24/150/.4는 180cm 후보보다 작은 카메라 분리 상한을 유지하기 위한 개발 선택. TX1200 3회 기존 132.00cm 중앙값 → 근사 34.29cm (74.0% 감소), 재생 최악 47.87cm, 정상/250ms/90°에서는 무개입. 기존 자료에 BOTH 조건 없음. 충돌 및 실제 카메라 호출 순서, 실제 플레이어 체감 미포함. 독립 holdout 아님. 재생 자료 Tools/Ravs/results_v22 포함.

## 로그 및 분석
결과 `Saved/Experiments/LocalRubberbandRavsV22/<GUID>/` 전체 ZIP 전달. status/settings/trial_metrics/matrix_summary 및 RAVS의 samples/auto_events/mover_rollbacks.

```
python Tools/Ravs/analyze_v22.py "Saved/Experiments/LocalRubberbandRavsV22/<GUID>"
```
NumPy, pandas 필요. analysis_v22에 시행별/조건별/비교/peak_frame_diagnostics.csv 생성. 기존 v2.1 로그로 호환 검증. 주요 신규 CSV 필드: safety_projection_x/y(캐릭터 R7~R10/R12 V2 최종 gap projection만, soft saturation 및 다른 snap은 제외), base_camera_x/y/z, camera_ravs_offset_x/y, accepted/limited/blocked, residual_x/y, camera_calc_frame/sample_engine_frame. 실제 카메라 위치는 PlayerCameraManager 기록, base+offset은 CalcCamera에서 계산한 값. 프레임 차이 및 불일치 검사를 확인. 샘플 시점이 달라질 수 있으므로 지표를 강제적인 물리 인과관계로 해석하지 않음. 최소 필요 캐릭터 이동량 계산은 기본 maxGap 220cm 가정. Jerk는 시간 간격 기반 수치 미분이며 보정만의 Jerk와 정상 이동 Jerk를 정확히 분리한 것은 아님.

## 채택 판단
Micro에서 정상 통신 추가 offset 0, 90° 기존 수준 유지, BOTH 500ms 악화 없음, TX1200 최대 이동량 큰 감소(목표 R10 대비 50% 이상), P99 가속도/Jerk 악화 없음, 카메라 offset ≤150cm, 종료 잔여 0, 캐릭터 위치 정합성 R10 수준 유지 확인. 3반복은 선별 실험. 이후 필요 시 Confirm과 수동 벽·카메라 회전·전투·조준 검증. 자동 실험은 실제 게임 플레이 체감 평가를 대체하지 않음.
