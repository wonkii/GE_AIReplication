# Mover 본인 러버밴딩 원인 규명 — 1차 탐색 실험

## 목적
새 보정 알고리즘을 적용하지 않는다. 기존 Parity Pawn의 Mover/Network Prediction과 카메라, 기본 스무딩 설정을 유지한다. B의 원격 캐릭터 실험과 달리 Autonomous Proxy를 대상으로 지연/지터/손실 및 송수신 방향별 보정 발생을 비교한다. 이 단계에서 인과관계나 체감 개선율을 확정하지 않는다.

## 설치 및 실행
기존 AIReplication_Mover_Parity_Patch 적용 프로젝트에 이 ZIP을 덮어쓴다. UE 5.8 Development Editor 빌드. 기존 Lv_LocalRubberbandCompare에서 PIE Play As Client, Number of Players 1, Run Under One Process ON, PIE Network Emulation OFF. 빈 평지와 기존 PlayerStart를 사용한다. 처음 실행은 기존 CMC가 소유된 상태에서 입력 매핑이 준비된 뒤 K를 누른다. 수동 이동/시점 입력 금지. K/N/O 재입력으로 취소 가능. N/O는 기존 ABC 실험 그대로다. 연구 중 디버그 구체는 숨긴다. 각 시험 새 Mover Pawn, 매핑 준비 후 2초 대기, 20초 입력. 각 trial의 처음 5초 정상, 이후 15초 조건 적용. W 2초, S 2초, release 1초 반복. BURST_BOTH의 경우 6.5/11.5/16.5초에 1.2초 양방향 손실 100%. 종료/취소 시 네트워크 설정과 look 입력 복원. 완료 메시지 및 폴더 확인. 첫 trial의 N0에서 W/S 동작 확인.

## 조건 (클라이언트 NetDriver 기준; ms는 편도 주입 설정, 실제 RTT 아님)
| 이름 | TX | RX |
|---|---|---|
| N0 | 0 | 0 |
| L200_RX | 0 | 고정 200ms |
| L200_TX | 고정 200ms | 0 |
| L100_BOTH | 고정 100ms | 고정 100ms |
| J100_300_RX | 0 | 100~300ms |
| J100_300_TX | 100~300ms | 0 |
| P3_RX | 0 | 3% 손실 |
| P3_TX | 3% 손실 | 0 |
| BURST_BOTH | 1.2초 100% | 1.2초 100% |

각 3회, 총 27 trial. 순서 정방향/역방향/정방향. 독립 seed를 고정하지 않으며 엔진 packet emulation은 실제 도착 타이밍 계측과 동일하지 않다. 송신 지터는 엔진의 순서/손실 처리에도 영향을 줄 수 있어 순수 지터라고 단정하지 않는다. 설정 읽어 확인하고 Output Log [LRB Research]에 출력한다. 540초 입력 구간과 준비 시간이 추가된다. 조건 변화 후 0.5초는 분석에서 제외한다(원시 CSV에는 포함).

## 결과
Saved/Experiments/LocalRubberbandMoverResearch/<GUID>/
- samples.csv: 기존 계측 + research_trial, condition, profile_applied, client_last_sim_frame, server_last_sim_frame, reported_vx/vy/vz, sim_intent_x/y/z(조회 불가 시 NA)
- mover_rollbacks.csv: 기존 콜백 프레임 + research_trial, callback_root_xyz(콜백 시점 Actor 위치, 보정 전후 차이 아님)
- auto_events.csv: 입력 및 조건 적용, 시험 완료/취소

`python Scripts/Analysis/analyze_mover_research.py "Saved/Experiments/LocalRubberbandMoverResearch/<GUID>"`

완료/입력/조건/샘플/롤백 기록 일관성 검사 후 research_trial_metrics.csv 및 (콜백이 관측된 경우) research_rollback_intervals.csv 생성. N0를 기준으로 조건별 3회 중앙값을 비교한다. 초과 속도는 750cm/s 기준의 **시간 비율**, 최대 프레임 이동량과 별개로 기록한다. 입력 반대 이동은 정상 관성까지 포함하는 raw 값이므로 N0 및 입력 전환 시점과 비교한다. Rollback interval은 같은 두 화면 샘플 사이의 콜백들을 묶어 본다. root/visual/camera 이동 벡터 및 입력 방향 투영을 기록하나 일반 이동과 보정이 합쳐진 관측값이며, 실제 reconcile delta가 아니다.

## 연구상 중요한 한계와 후속 실험
- 서버 현재 위치 vs 클라이언트 현재 위치는 같은 프레임 오차가 아니다. 새 frame 태그는 GetLastTimeStep 기반 post-actor snapshot의 관측상 프레임 매칭이며 frame 중복/누락이 가능하다. same_frame_pairs 및 active_client_frames로 매칭 범위를 확인한다. GetLastTimeStep 반환 상태와 root transform의 정확한 시점 대응은 UE에서 검증 필요. 매칭이 부족하면 수치 해석을 보류한다.
- 정확한 ShouldReconcile 입력 상태, 롤백 전후 동일 프레임 state 및 resimulation 최종 상태는 다음 단계에서 엔진 트레이스 또는 시뮬레이션 콜백을 통해 직접 확인한다. 이번 패치는 그 내부 값을 직접 획득하지 않는다.
- OnWorldPostActorTick 샘플은 최종 화면 렌더 결과가 아니며, 스무딩 설정 실제 활성화/카메라 Tick 순서 확인이 필요하다. Visual offset 0은 스무딩 미작동의 확정 증거가 아니다.
- 입력은 자동 W/S/release만, 평지, 3회 탐색 시험이다. 지터 폭/고정 지연 수준/손실 수준 세분화, 방향/점프/장애물, 별도 프로세스 검증 및 사용자 체감 검증은 후속 단계다.
- 이 환경에서 UE 빌드/PIE 실행 불가. C++ 순수 일정 및 Python 분석 테스트만 검증했다.
