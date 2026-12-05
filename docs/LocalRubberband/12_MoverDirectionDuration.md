# Mover 원인 규명 2차 — 방향/단절 시간 통제 실험

## 목적
K 시험에서 관찰된 송신 장애와 반전 시 큰 위치 변화의 관계를 독립적으로 검증한다. Mover 기본 이동, Network Prediction, 서버 권위, 시각 스무딩 설정을 변경하지 않는다. 기존 K/N/O는 그대로 유지. J는 입력 생산기에 시험 전용 월드 방향 벡터를 제공한다(Autonomous Proxy만). 서버 입력을 덮거나 transform을 이동시키지 않는다. Enhanced Input 키 매핑의 방향별 차이를 피하기 위해 J에서만 입력 생산기 경로로 직접 전달한다.

## 실행
CauseResearch 패치 적용 상태에서 ZIP 덮어쓰기, 에디터 종료 후 Development Editor 빌드. Lv_LocalRubberbandCompare, Play As Client, 1 player, Run Under One Process ON, PIE Network Emulation OFF. 빈 평지에서 출발하여 충분한 이동 공간(최대 약 27.5m)을 확보. CMC 입력 매핑이 준비된 뒤 J. 수동 키/마우스 조작 금지. J/N/O/K 재입력으로 취소. AUTO COMPLETE 확인. 정상 상태에서도 화면이 계단형이면 계측/스무딩 문제가 별도로 남는다. 이번 실험은 보정 개선율을 주장하지 않는다.

## 실험 설계
- 속도 500cm/s (기존 Pawn 설정 유지, 실측 속도 확인), 16개 조건, 각 5회, 총 80회. 회당 7.5초. 새 Pawn과 같은 PlayerStart, 준비 2초 이상. 순서는 각 반복 내 순열과 시작점 순환. 난수 시드 고정 아님. 600초 순수 trial 시간 외 준비 시간 추가.
- t=0 전진, t=2.50 단절(또는 sham), t=2.55 각도 변경(0도는 직진 유지), t=2.50+duration 부근 복구(실제 event 시각 기준), t=5.50 입력 해제, t=7.50 종료. 장애 시작 후 50ms에 방향 변경하는 설계. 실제 이벤트 오차 기록. 짧은 100ms 조건은 특히 스케줄 정확도와 실제 입력 전달 확인 필요.
- N0: 방향 0/45/90/135/180도 (5개), 단절 없음. 정상 관성 대조군.
- TX 100% 손실 0.5초: 같은 5개 각도. 방향 효과.
- TX 100% 손실, 180도: 0.1/0.25/1.0/1.2초 추가(0.5초는 위와 공유). 지속 시간 효과.
- RX 및 BOTH 100% 손실, 0.5초, 180도: 각 1개. 송수신 방향 효과.
- 속도 변화 및 장애물/점프/Enemy는 이후 실험으로 보류. 직접적인 패킷 도착 로그는 없음. 단절 설정 시각과 실제 유실/입력 사용 기간은 다를 수 있음.

## 결과
Saved/Experiments/LocalRubberbandMoverMatrix/<GUID>/
- auto_events.csv: trial 및 sham/burst/turn/release 실제 wall-clock 이벤트
- samples.csv: 기존 렌더 프레임에 가까운 post-actor 관측값 + script_intent_xyz (J의 실제 의도는 auto_input이 아니라 이 필드)
- mover_rollbacks.csv: 기존 롤백 콜백
- simulation_ticks.csv: 서버/클라 OnPostSimulationTick 콜백, server frame, base/step time, resim/first_resim 플래그, 캐시 GetLastTimeStep, GetLastInputCmd의 이동 벡터, root 위치, 보고 속도. callback과 cache frame/base time이 일치하는 샘플만 비교. GetLastInputCmd가 해당 콜백에 실제로 대응하는지는 실행 후 검증해야 한다. 이 CSV는 ShouldReconcile 인수 자체가 아니라 콜백 시점 관측이며 root와 캐시의 정확한 대응도 별도 확인 대상이다.

`python Scripts/Analysis/analyze_mover_matrix.py "Saved/Experiments/LocalRubberbandMoverMatrix/<GUID>"`

완료/순서/조건/이벤트/샘플 검증. matrix_trial_metrics.csv와 matrix_condition_metrics.csv 생성. 정상 같은 각도 기준 raw 역방향 및 측면 이동량 차이, 최대 시각적 변화, 롤백 포함 구간 최대 root step. 서버와 클라의 동일 frame/base/step 콜백 관측 비교, 최초 비재시뮬레이션 위치와 해당 프레임의 재시뮬레이션 관측 revision을 구분한다. cache_match_fraction 및 frame_match_fraction이 낮으면 비교 보류. 모든 tick 위치 변화는 일반 이동이 섞일 수 있으며 최종 reconcile delta와 동일하지 않다. 정상 대조군과 큰 보정 조건을 구분하여 판단한다.

## 가설
동일 속도/일정한 방향/장애물 없음에서 상대속도 크기 = 2 V sin(theta/2). 시간에 따른 현재 위치 차이는 상대속도 벡터 적분. 이는 같은 시뮬레이션 프레임의 예측 오차 또는 최종 재조정량과 동일하지 않다. 실제 입력 불일치 시간 및 속도 벡터와 대조하고, 명목 각도/장애 시간에 대한 오차/재조정량의 분포를 추정한다. 먼저 방향, 시간, 송수신 효과를 별도로 비교하고 추후 속도 변화 실험.

## 엔진 내부 검증 (별도)
공식 API: https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8 및 FMoverTimeStep. OnPostSimulationTick은 재시뮬레이션 여부와 무관하게 호출된다고 문서화되어 있다. Network Prediction Insights 플러그인과 NetworkPrediction trace 채널을 활용해 입력/상태/롤백 기록을 교차 검증할 수 있다. 에디터에서 Trace 채널 활성 여부를 확인하고 가능하면 Unreal Insights로 같은 시험의 일부를 기록한다. 엔진 내부의 정확한 비교값은 설치된 엔진의 `MoverDataModelTypes.cpp`의 `FMoverDefaultSyncState::ShouldReconcile` 및 NP rollback service 구현을 확인해야 한다. 본 패치는 엔진 파일을 수정하지 않으며 ShouldReconcile 직접 계측은 아직 미완료. 필요시 UE 설치 폴더의 해당 함수 구현과 delegate 선언을 제공하면 직접 계측 설계 가능.

## 검증 한계
오프라인 Python 단위 테스트 및 순수 C++ 일정 테스트 통과. UE 5.8 설치 환경 없음으로 C++ 빌드/UHT 및 실제 동작 미검증. OnPostSimulationTick의 delegate 인자 및 reflection 캐시 시점은 설치 엔진 확인 필요. OnWorldPostActorTick은 최종 렌더 픽셀 계측 아님. 5회 반복은 초기 추세 탐색용. 실제 사용자 체감이나 전투 판정 검증은 아직 아니다. 새 완화 알고리즘 없음.
