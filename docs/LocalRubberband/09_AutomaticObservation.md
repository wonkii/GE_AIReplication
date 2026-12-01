> 최신 비교 Pawn 및 N-key 정상 관측은 [10_MoverParity.md](10_MoverParity.md) 참고. 기존 O-key 장애 일정은 유지합니다.

# 자동 관측 A/B/C — UE 5.8

## 목적과 적용

`Lv_LocalRubberbandCompare`에서 직접 키를 조작하는 대신 일정한 입력을 세 이동 모드에 반복하고, 기존 telemetry의 위치·속도·롤백/교정 정보를 자동 저장한다. 기존 1/2/3, R, V 수동 기능과 기존 자동/수동 맵은 유지한다. Mover 또는 CMC 보정 알고리즘 자체는 변경하지 않는다.

1. 이전 Mover Telemetry 패치까지 적용된 프로젝트에서 PIE 및 에디터를 종료한다.
2. 새 ZIP을 프로젝트 루트에 덮어쓴다. Build.cs, uproject, 레벨은 수정하지 않는다.
3. Development Editor x64 빌드 후 에디터를 열고 기존 `Lv_LocalRubberbandCompare`를 실행한다. Play As Client / Number of Players 1 / Run Under One Process ON / PIE Network Emulation OFF. 기존 Mover 플러그인 및 Network Prediction 설정을 유지한다.
4. 게임 화면에 포커스를 두고 WASD/마우스/패드 입력을 모두 놓은 상태에서 **O (영문 O)** 를 누른다. 1→2→3 순서로 자동 관측한다. 각 모드에서 서버가 동일 PlayerStart를 사용해 새 Pawn을 생성하며, 빙의 및 W/S 매핑을 확인한 후 최소 2초 대기한다. 새 Pawn의 충돌 때문에 실제 스폰 위치는 엔진이 조정할 수 있다. PlayerStart 주변에 양방향으로 충분한 평지가 있어야 한다. 시작 각도는 PlayerStart yaw를 사용한다.
5. 관측 중에는 조작하지 않는다. 마우스 시점 입력은 임시로 무시하며 1/2/3/R은 잠근다. 실제 키/패드 입력은 완전히 차단하지 않으므로 관측에 섞이면 안 된다. O를 다시 누르면 취소된다. PIE 종료도 취소로 기록한다. 네트워크 설정, 시점 입력, 자동 손실 토글을 복원하고 기존 수동 모드로 돌아간다. 완료/취소 시 마지막 Pawn에 머물며 원래 모드로 자동 복귀하지 않는다.

## 고정 입력 및 장애 일정

각 모드에서 20초, 5초 주기 네 번. 0~2초 W, 2~4초 S, 4~5초 정지(키 해제)를 반복한다. 첫 5초는 정상 통신 기준 구간이다. 시험 경과 6.5, 11.5, 16.5초에서 양방향 100% 패킷 손실을 1.2초간 설정한다. 손실 도중 W→S 전환이 발생한다. 실제 설정 시점은 프레임 단위이며 단조 실시간 시계로 기록한다. 정상 구간은 PIE 원래 네트워크 설정이다. PIE 별도 에뮬레이션을 켜지 않는다. 전체는 60초의 시험 구간 + Pawn 전환 및 준비 시간이다.

공개 UPlayerInput::InputKey와 FInputKeyParams를 사용해 W/S press/release를 보내므로 실제 Enhanced Input 매핑과 Mover/CMC 이동 처리 경로를 사용하도록 설계했다. 이동 루트를 순간 이동시키거나 서버에 클라이언트 위치를 반영하지 않는다. 첫 정상 주기에서 전진/후진 방향 이동(30cm 이상)을 확인한다. 입력 미작동, Pawn 교체 실패, 매핑 대기 초과, 긴 tick/샘플 공백, 파일 쓰기 실패 등은 중단 사유로 기록한다. 자동 시험 도중 기존 R 스케줄은 중지한다. 전환/준비 구간에는 자동 샘플을 기록하지 않는다. 사용자 입력 혼입 또는 모든 충돌을 검출하는 것은 아니므로 결과를 눈으로도 확인한다.

## 결과 파일

`Saved/Experiments/LocalRubberbandCompareAuto/<GUID>/`

- `samples.csv`: 기존 telemetry 컬럼 + `auto_trial_s`(모드별 상대 시간), `auto_input`(W/S/REST). `time_s`는 자동 실행 시작 기준 단조 시간, mode는 1/2/3, segment는 모드별 새 구간. 기존 수동 파일에는 두 신규 컬럼이 NA로 들어간다.
- `mover_rollbacks.csv`: 기존 Mover 롤백 이벤트. `time_s`는 같은 자동 실행 시간축이다. 데이터 행이 없어도 정상적으로 롤백 이벤트가 없었던 경우일 수 있다.
- `auto_events.csv`: `run_start`, `trial_prepare`, `trial_start`, `input`, `burst_start`, `burst_end`, `trial_complete`, `run_complete` 또는 `run_abort`의 실제 시각과 사유. 준비 구간의 trial_time_s는 NA. 완주 판정은 `run_complete`가 있고 1/2/3 각각 `trial_complete`가 존재해야 한다. 중단 파일은 보존하지만 완주 데이터와 합치지 않는다.

HUD에 AUTO 1/3~3/3, 시험 경과 시간, 현재 W/S/REST, 장애 상태를 표시한다. 완료 후 Output Log `[LRB Auto]`에서도 폴더 및 사유를 확인할 수 있다. CSV는 버퍼링 후 주기적으로 기록하며 완주/취소/정상 종료 시 flush한다. 비정상 종료는 마지막 데이터가 유실될 수 있다.

선택: 프로젝트 루트에서 `python Scripts/Analysis/check_mover_auto_run.py "Saved/Experiments/LocalRubberbandCompareAuto/<GUID>"`로 입력 일정, 장애 시점, 샘플 범위 및 완료 마커를 검사한다. PASS는 기록 범위 검사이지 완화 효과의 증명이 아니다.

## 해석 및 후속 검증

동일 입력과 장애 조건은 동일 위치 궤적/동일 보정 횟수를 보장하지 않는다. CMC/Mover의 최대 속도, 가속/감속, 충돌, 카메라, 애니메이션 설정은 아직 같지 않다. 패킷 손실도 러버밴딩을 반드시 발생시키지 않는다. 각 모드의 정상 구간과 장애 구간을 비교하고 CMC callbacks, Mover rollbacks를 다른 이벤트로 유지한다. `server_now_gap_cm`은 동일 시뮬레이션 프레임의 예측 오차가 아니다. 첫 비교 이후 독립 반복과 순서 균형화, 이동 설정 일치 및 동일 프레임 계측을 추가할 예정이다. 이번 기본 시험은 고정 1→2→3 순서, 모드당 한 번이며 세 번의 손실은 독립 반복이 아니다.

## 검증 범위

엔진 독립 C++ 일정 테스트(`Scripts/Analysis/test_local_rubberband_auto_plan.cpp`)를 실행했다. 실제 UE 5.8 UHT/C++ 빌드, 키 주입/Enhanced Input 매핑, Pawn 전환, PIE CSV 출력은 미검증이다. 실제 설치 엔진에서 먼저 1회 시험 후 `run_complete` 및 CSV를 확인해야 한다. 공식 공개 API: https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UPlayerInput/InputKey 및 https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FInputKeyParams?application_version=5.8 .
