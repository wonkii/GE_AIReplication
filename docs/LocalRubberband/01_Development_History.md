# RAVS 개발 및 알고리즘 변경 이력

> 현재 기준: AMR v0.2.1 (2026-12-07). [05: 시각 완화 기준선](05_TX_Recovery.md), [07: AMR 현행 사양](07_AMR_PlayDemo.md). 아래 이전 버전의 명령과 수치는 역사적 기록이며 최신 추가 절을 우선한다.


기준일: 2026-12-06 · 기준 구현: v2.4.2 · 다음 개발: v3.0 (계획)

**관리 규칙 (누적형)**: 기존 버전 내용은 삭제하거나 최신 내용으로 덮어쓰지 않는다. 새 버전이 나오면 파일 끝에 `## vX.Y.Z — 제목`을 추가하고, 그 아래 `### 변경 사항 / 검증 / 결정` 등 필요한 항목을 작성한다. 오기 수정은 해당 버전 아래 정정 근거를 남기거나 최신 버전의 정정 항목에 기록한다. 구현, 실측, 오프라인, 제안 및 미검증을 명시한다. 원본 문서에 적힌 과거 시점의 미검증/예상/권장 문구는 당시 상태를 나타내며 최신 상태와 혼동하지 않는다. 원본의 프로젝트 상대 경로는 프로젝트 루트 기준이며, 이 통합 파일의 위치에서 링크가 직접 연결되지 않을 수 있다.

설계, 모드, 파라미터, 소스 변경 및 버전별 구현 배경. 과거 설계는 그대로 보존하고 변경 내용은 해당 후속 버전에 추가한다.

관련 문서: [00 RAVS 이전 연구 및 기준선 기록](00_Pre_RAVS_Research.md) · [02 RAVS 실행 및 실험 가이드](02_Experiment_Guide.md) · [03 RAVS 실험 결과 및 검증 이력](03_Experiment_Results.md) · [04 RAVS 연구 계획 및 후속 개발 이력](04_Research_Roadmap.md)


---

## v1.0 — R0–R6 캐릭터 보정

> 출처: `RAVS_v1_guide.md`.

### 이번 버전의 변경 요약

초기 구현. 캐릭터 수평 오프셋 후처리, R0~R6 모드 추가.

### 설계

`Capsule -> NativeVisualAnchor -> MitigationVisualAnchor -> Mesh -> CameraBoom (visual follow)`.
Mover는 NativeVisualAnchor만 제어하고, RAVS는 로컬 Autonomous Proxy에서 후처리 XY 오프셋만 변경한다. Root/collision/replication/input prediction은 직접 수정하지 않는다. SpringArm의 기존 충돌 테스트는 유지한다. 제공 NP 소스에서 보간 finalize는 world pre-actor 단계에서 수행되며 RAVS는 PrePhysics tick, CameraBoom은 RAVS tick prerequisite를 갖는다. 실제 프레임 순서는 PIE에서 확인해야 한다.

- 롤백 delegate로 최근 120ms 보정 허용 창 생성. 실제 보정량이 직접 제공되지 않아 native 위치 차분에서 전/현 속도 사다리꼴 적분을 빼서 residual 추정. 임계값은 max(12cm, 기대 이동량 × 1.25). 롤백 콜백 자체를 위치 보정으로 간주하지 않는다.
- 감쇠 오프셋: 잔여 오프셋 - 새 residual, 목표 시간 0.10~0.45s (기본), 반대 방향이면 최대 35% 증가, 시간 배율/최대 .55s 제한. 95% 목표의 지수 감쇠, 가속도 제한은 일반 감쇠 단계에서만 적용.
- 추가 오프셋 최대 180cm, 총 수평 gap 목표 220cm. Native gap이 더 크면 기존 gap을 악화시키지 않는 정책이지 총 gap 절대 상한이 아니다. Deadline .65s 및 연속 rollback quiet gate; hard clamp, collision, deadline 시 급격한 변화가 남을 수 있다. 가속도/속도 제한은 전체 출력의 하드 보장이 아니다.
- 전체 모드에서 capsule 중심에서 목표 수평 위치까지 sphere sweep(반경 capsule × .8), blocked 시 추가 오프셋 제거. Mesh clipping을 완전히 방지하지 않으며, native offset 자체와 물리 충돌은 고치지 않는다. 별도 회전/수직/카메라 독립 필터는 구현하지 않았다. 일반 카메라 회전/조작 반응을 유지하기 위한 설계 선택이다.
- 실험용 pawn만 수정. Mover의 PrimaryVisualComponent를 일반 SceneComponent로 변경했기 때문에 native montage 및 mesh-specific API 의존성이 있는 본 게임에는 그대로 적용하지 않는다. 현재 실험 pawn은 single-node locomotion blendspace를 사용한다. G로 R0 parity 확인 필요.

### 모드

| 모드 | 동작 |
|---|---|
| R0 | native smoothing + visual camera, 추가 필터 없음 |
| R1 | 고정 150ms 지수 감쇠, 새 보정마다 교체 |
| R2 | magnitude-adaptive |
| R3 | R2 + 잔여 오프셋 누적, episode deadline |
| R4 | R3 + 이동 방향 인지 |
| R5 | R4 + correction rate 완화 + presentation collision sweep |
| R6 | R5 + 튜닝 후보: timeScale 1.25, accel 24000 cm/s² (기본 cvar 기준) |


---

## v1.1 — 자동 PIE Full Suite

> 출처: `RAVS_v1_1_auto_suite.zip / docs/Ravs/AutoSuite.md`.

### 이번 버전의 변경 요약

자동 시작/종료, 18회 baseline gate 및 560회 비교. 코어 알고리즘 유지.


---

## v1.2 — 수동 Interactive Demo

> 출처: `RAVS_v1_2_guide.md`.

### 이번 버전의 변경 요약

수동 모드 전환·손실 주입·마커·HUD 추가. Pawn/코어 변경 없음.


---

## v1.2.1 — 빌드 핫픽스

> 출처: `RAVS_v1_2_1_build_hotfix.zip 및 이전 빌드 오류 기록`.

### 변경 사항

`LocalRubberbandComparisonSubsystem.cpp` 한 파일 교체. 기존 `C` 지역 변수 shadowing(C4456) 해결을 위해 수동 헤더 상태 변수를 `bManualHeaderOk`로 구분. 알고리즘 변경 없음.


---

## v2.0 — R7–R10 및 Fast/Detail

> 출처: `RAVS_v2_guide.md`.

### 이번 버전의 변경 요약

R7~R10 추가, 핵심 6조건, 경량 로그.

### 모드

R0~R6 코어 보존. R7: 누적 오프셋이 상한에 접근할 때 새 요청을 soft saturation, 최종 hard cap 유지. R8: 이동 의도 평행/수직 오프셋에 개별 감쇠(기본 수직 시간배율 1.25). R9: 제한 시간 직전 250ms 이하 구간에서 finite-time 수렴 목표를 점진적으로 적용, 확장/overshoot 억제. 마지막 안전 리셋 유지. R10: 탐색 후보(기본 threshold 12cm, maxOffset 180cm, maxGap 220cm, timeScale 1.5, lateralScale 0.5, softStart 0.75, deadline .65s, accel 24000cm/s², maxSpeed 1800cm/s). R6 기본 timeScale 1.25, accel 24000. CVar 기본값에서 preset 배율 적용. R7~R9는 R6 시간 배율/가속도 유지. 추가 수평 보정만 대상으로 하며 충돌 안전 검사는 그대로 유지한다. 가속도·속도 제한은 안전 우선 분기에서 우회될 수 있으며 보장된 최댓값이 아니다. 큰 순간 보정이나 deadline에서 snap이 여전히 가능하다.


---

## v2.1 — R11 및 Micro

> 출처: `RAVS_v2_1_guide.md`.

### 이번 버전의 변경 요약

R11 적응 임계값/동적 예산 추가. R10 보존.

### R11 (R10 독립 보존)

- 최근 롤백의 지수 감쇠 누적량(0.10s), 잔차 방향 일관성(0.06s)을 이용해 12→10cm 가변 검출 임계값. 기존 정상 이동량×1.25 하한과 롤백 120ms gate 유지. 롤백이 없으면 개입하지 않음.
- 보정 규모=max(episode 최대 native-root 수평 gap, 1.5×잔차 크기). 규모 30~130cm에서 smoothstep으로 35~180cm 오프셋 예산 확대. 에피소드 중 예산이 축소되어 생기는 튐 방지. 작은 규모 수렴시간 배율 0.8에서 큰 규모 1로 증가(기본 R10 1.5배 적용 후).
- 심각도에 따라 soft-limit 시작 비율 .75→.98. 높은 심각도에서 오프셋 수용 여유를 더 활용. 잔여거리·속도·가속도에 따른 deadline reserve 적용. 650ms deadline, 180cm 추가 상한 및 max(220cm, native gap) 총 수평 gap 정책 유지. 최종 안전 제한·충돌 실패 시 오프셋 즉시 제거 가능, 절대적 가속도 보장 아님. 수평 presentation만 수정.
- `samples.csv` 끝에 `ravs_effective_threshold_cm`, `ravs_episode_budget_cm` 추가 (R11 외 NA). `ravs_v21_settings` 이벤트와 settings.txt에 preset 기록. R11 추가 상수는 RavsCore.h에서 조정; 신규 CVar 아님.


---

## v2.2 — R12 독립 카메라

> 출처: `RAVS_v2_2_guide.md`.

### 이번 버전의 변경 요약

R12: R10 캐릭터 코어와 별도 카메라 안정화.

### 알고리즘

R12 캐릭터 코어는 R10과 같은 stepV2 경로와 파라미터를 사용. 기존 서버 권위, Capsule, Mesh/Native Visual, Spring Arm 계층 유지. Pawn::CalcCamera가 Super::CalcCamera에서 기본 POV를 구한 다음 로컬 Autonomous Proxy R12의 최종 POV Location에만 XY 오프셋을 더함. 카메라 회전, FOV 및 Z는 변경하지 않음. 프레임당 한 번 코어 상태 갱신.

정상 이동 예상량은 이전·현재 속도의 사다리꼴 적분. 화면용 캐릭터 위치의 잔여 변위가 24cm를 초과하고 최근 롤백(120ms) 또는 캐릭터 안전/강제 수렴/충돌 제한이 있을 때, 기본 카메라 위치 변화에 실제로 반영된 같은 방향 성분만 상쇄. 추가 카메라 오프셋의 크기를 150cm로 제한. 새 보정이 없는 프레임에 지수 감쇠 (95% 수렴 목표 0.40초, 최대 감쇠 이동 속도 1200cm/s, 잔여 0.25cm 미만은 0). 새 보정 프레임에는 바로 감쇠하지 않음. 이 시간은 단일 보정의 목표이지 연속 보정의 절대 종료 보장이 아님. 캐릭터 상한 180cm, 총 위치 차이 정책 220cm/기존 native gap 유지.

카메라 충돌 시 기존 Spring Arm collision fix 적용 여부를 우선 검사. 추가 위치까지의 기본 카메라 경로 및 arm origin 경로에 sphere sweep(ProbeChannel, 최소 반경 5cm)을 수행. 충돌 시 추가 offset 제거, 원래 POV 사용. 이런 강제 제거는 새로운 위치 튐을 발생시킬 수 있음. 카메라 상대 거리, 가시성, 조준/카메라 기반 trace의 변화 가능성이 있으므로 실제 게임에서 검증 필요. 캐릭터 러버밴딩 자체는 R10과 동일하며 이 버전의 주요 개선 대상은 화면 이동.


---

## v2.3 — R13 Quintic 복구

> 출처: `RAVS_v2_3_guide.md`.

### 이번 버전의 변경 요약

R13: Quintic, 카메라 상한 180cm.

### 알고리즘

R13은 R10 캐릭터 보정 및 R12의 카메라 감지/충돌 처리 유지. 카메라 수평 오프셋만 변경.
- R12: threshold 24 cm, cap 150 cm, 95% settle 0.4 s, decay speed 1200 cm/s.
- R13: threshold 24 cm, cap 180 cm (실험 후보), quintic nominal duration 0.4 s, recovery step speed target 1200 cm/s. Duration >= 1.875*|offset|/maxSpeed. 새 보정에서 현재 rate/acceleration을 초기조건으로 재계획. 상한 투영/충돌 차단/속도 클램프에서는 연속성을 보장하지 않음. 0.25cm 미만과 rate 5cm/s 미만에서 snap, 종료 상태 0.
- 복구 이동 속도 제한은 최종 카메라 속도 제한이 아님. 수평만 적용, 회전 및 Z 그대로. 180cm 상한은 150cm 기존 설정 대비 30cm 추가 허용이며 실제 게임 안전성은 미확정.
- Critically damped spring 구현도 코어/재생에 포함, 현재 PIE R13은 quintic만 사용.
- 기존 R12는 동일한 입력에서 기존 코어와 출력 동일성 50,000스텝 확인. R10/R13 캐릭터 코어 20,000스텝 동일성 확인. 실제 엔진 빌드/실행 미검증.


---

## v2.4 — R14 Motion-Aware 복구

> 출처: `RAVS_v2_4_guide.md`.

### 이번 버전의 변경 요약

R14: 최종 변위 예산 기반 복구, 상한 180cm 유지.

### 알고리즘

R10 캐릭터 코어를 변경하지 않는다. R13의 카메라 수평 보정 감지(24cm), 180cm 카메라 상한, 1200cm/s 추가 복구 이동 제한, 기존 Spring Arm 및 Sphere Sweep 안전 검사 유지. R14는 Quintic 복구 중에만 기본 카메라 변위 B와 요청 복구 변위 M의 합을 고려한다.

- L = max(1600*dt, |B|), choose largest alpha in [0,1] with |B+alpha*M| <= L. Quadratic positive root; no extra acceleration of already-over-budget base movement in this frame. B and M are 2D world-space vectors. Opposing directions can use more of the recovery increment.
- Proposed increment is limited by recovery speed and offset ball before projection. Clipped step replans from actual applied increment with acceleration estimate clipped to 2000 cm/s² and remaining time >= 120ms. Initial target 350ms (not hard deadline); no hard terminal speed/acceleration/jerk guarantee. Small final snap also checked against full-frame budget.
- Fresh correction acceptance, collision resets, invalid dt resets are exceptions; there is no absolute final camera speed cap. When base alone is too fast recovery cannot worsen its magnitude, but cannot always reduce it. Long continuous motion may postpone convergence; no forced deadline was added to the camera branch. Character safety and collision priority unchanged. Rotation/Z remain unfiltered.
- `camera_budget_limited`, `camera_recovery_scale`, `camera_base_speed_cm_s`, `camera_final_budget_cm_s` appended to CSV. R14 camera settings recorded in settings.txt and ravs_camera_settings. Logged budget is effective (max target and base speed). Core uses CalcCamera dt, CSV analysis uses sample dt; compare only same-frame valid samples and allow time/rounding differences.


---

## v2.4 (Micro 회귀 검증) — 동일 코드의 후속 실행

> 출처: `RAVS_v241_analysis 및 기존 실험 기록`.

### 변경 사항

별도 알고리즘 변경 없음. `Trials_v2_4_1.zip`은 Micro 결과 파일명이며 새 v2.4.1 패치로 간주하지 않는다.


---

## v2.4.2 — 최종 90회 종합 검증

> 출처: `RAVS_v2_4_2_guide.md`.

### 이번 버전의 변경 요약

종합 프로필 13 추가. 알고리즘 변경 없음.

### 최종 평지 구조 (완료 보고서)

러버밴딩은 클라이언트 예측과 서버 권위 상태의 차이를 재조정할 때 나타나는 시각적 위치 불연속이다. 손실·지연·입력 방향 전환·충돌 등은 불일치를 키울 수 있다. 연구 방향은 예방(불일치 자체 감소), 완화(표시 충격 감소), 복구(일치 상태로 수렴) 중 완화와 복구다.


### 표시 계층 분리

| 계층 | 역할 |
| --- | --- |
| 서버 / Mover | 권위 위치, 예측, 롤백, Capsule 충돌 유지 |
| Native Visual Anchor | Mover의 기본 시각 보간 위치 |
| Character RAVS (R10) | 롤백 잔차 추정, 연속 오프셋 누적 및 방향별 감쇠, 안전 거리 투영 |
| Mesh / Spring Arm | 보정된 캐릭터 표시 및 기존 카메라 충돌 검사 |
| Camera RAVS (R12–R14) | CalcCamera에서 독립 XY 오프셋, 추가 충돌 검사, 복구 궤적 |
| Final Camera POV | 최종 화면 위치; Z 및 회전은 직접 필터링하지 않음 |


### 핵심 계산 및 제약

캐릭터 잔차 = 현재 Native 위치 − 이전 Native 위치 − (이전 속도 + 현재 속도) × Δt / 2. 최근 롤백 120ms 창에서 임계값 max(12cm, 기대 이동량 × 1.25)를 적용한다. 새 잔차를 기존 오프셋에 누적하고, 최종 추가 오프셋을 180cm로 제한한다. 총 Visual–Root 목표는 max(220cm, Native–Root 거리)이며 절대 220cm 보장은 아니다.

R12 이후 최종 카메라 = 기본 카메라 + 독립 카메라 오프셋. R13은 5차 다항식으로 위치·속도·가속도를 고려하여 0으로 수렴시키며 R14는 복구량을 추가 제어한다. 기본 변위 B, 요청 복구 변위 M에 대해 ||B + αM|| ≤ max(1600Δt, ||B||)인 최대 α(0~1)를 선택한다. 충돌 또는 신규 보정 수용에서는 안전 정책을 우선한다.

> 보정은 서버 권위 위치나 네트워크 전송 자체를 변경하지 않는다. 속도 예산은 일반 복구 단계의 정책이며 전체 카메라 속도·Jerk의 절대 상한은 아니다. 근거: [1–6].

### 개발 이력 및 실험 자동화 (완료 보고서)

| 버전 / 모드 | 구현 및 결과 |
| --- | --- |
| v1 · R0–R6 | R0 기준, R1 고정 감쇠, R2 적응, R3 누적, R4 방향 인지, R5 안전, R6 튜닝. |
| v1.1–1.2.1 | 자동 RunSuite 및 수동 PlayDemo, 빌드 핫픽스. 전체 578회 약 92분. |
| v2 · R7–R10 | Soft Constraint, 방향별 감쇠, Deadline-aware 복구. Fast 54회 약 8분 35초. |
| v2.1 · R11 | 적응 임계값과 동적 예산. Micro 24회 약 3분 49초. 성능 개선 부족으로 보류. |
| v2.2 · R12 | 캐릭터/카메라 분리. Camera Micro 24회에서 TX1200 최대 105.28→40.63cm. |
| v2.3 · R13 | Quintic, 카메라 상한 150→180cm. Nano 12회에서 TX1200 35.29→18.97cm. |
| v2.4 · R14 | Motion-Aware 복구. Nano/Micro에서 TX1200 P99 속도 약 14% 감소 재현. |
| v2.4.2 | R0/R10/R12/R13/R14 최종 종합 90회. 알고리즘 소스 변경 없음. |


### 실패에서 얻은 설계 근거

R11의 낮은 임계값은 90° 조건의 수용 보정을 늘렸지만 최대 이동량을 낮추지 못했다. 1,200ms에서 안전 거리 투영이 최소 시각 이동량을 강제하는 사례를 발견해 R12의 분리 구조로 전환했다. R13은 빠른 완전 수렴을, R14는 기본 이동과 복구 이동의 합을 제한하는 데 집중했다.


### 반복 실험 비용 절감

전체 매트릭스 대신 6개 대표 조건(Fast), 4개 회귀 조건(Micro), 2개 심각 조건(Nano)을 사용했다. Nano는 약 1분 54초로 전체 실험 대비 97.9% 짧다. 이는 실험 범위 축소 및 오프라인 탐색 활용에 따른 절감이며 동일 검증량의 엔진 실행 가속은 아니다. R13 720조합(17,280 재생), R14 144조합+4 비교 설정(1,776 재생)을 실제 로그로 사전 선별했다.

> 중간 버전 수치는 해당 세션의 관측값이며 최종 종합 실험의 직접 비교 결과와 혼합하지 않는다. [1–7], 이전 실험 분석 자료 및 대화 기록.

---

## v2.4.2 이후 — 수동 데모 시각화 개선 (2026-12-06)

> 별도 데모 증분 패치. R0–R14 알고리즘이나 최종 90회 실험의 변경 버전이 아니다.

### 변경 사항

- `Ravs.PlayDemo` 및 기존 수동 Mover/RAVS 모드에 기울어진 탑뷰 카메라를 추가했다. 지면 법선으로부터 17.5°(UE Pitch -72.5°), 수평 FOV 65°, Spring Arm 700/1100/1700cm(NEAR/MID/FAR), 기본 MID. 기존 visual follow, Spring Arm 충돌 및 RAVS의 `CalcCamera` 보정 경로는 유지한다. 마우스 yaw는 유지하고 카메라 pitch/roll 상속만 제한한다.
- 기존 수동 마커 색상(빨강 Root, 파랑 Native, 초록 Display)을 유지한다. 같은 프로세스 PIE의 Dedicated Server에서 PlayerState ID와 Pawn 클래스로 매칭한 권위 캡슐을 자홍색 와이어프레임과 바닥 링으로 표시한다. 서버와 표시 위치 사이의 연결선 및 XY 거리도 제공한다. 시간 정렬된 예측 오차는 아니다.
- 각 계층의 발 위치에 해당하는 링과 최근 3초의 궤적을 추가했다. 최대 30Hz 저장, 채널당 최대 96점, 최신 위치까지 선분을 연결한다. 애니메이션 뼈의 개별 발 위치가 아니라 캡슐 하단 및 시각 오프셋으로 계산한 기준점이다. 롤백에 의한 이동도 선분으로 남긴다. 긴 샘플 공백, Pawn/모드 변경, 표시 전환 및 수동 삭제 시 궤적을 초기화한다.
- 수동 조작: C 카메라 거리 순환, V 전체 표시, X 궤적 표시, B 궤적 삭제. 카메라 변경은 WASD 입력 해제 및 복구 완료 시 허용하고 카메라 복구 상태를 초기화한다. 수동 제어 로그에 카메라/오버레이/궤적 설정을 추가한다.
- 수동 모드 종료 시 원래 카메라 설정을 복원한다. 자동 실험은 기존 카메라, 알고리즘, 조건 및 `samples.csv` 스키마를 유지하도록 분리했다. 새로운 표시를 켠 수동 로그는 기존 정량 실험의 직접 대체 데이터가 아니다.

### 검증 상태

소스 기반 변경 및 ZIP 구성 검토만 완료. UE 5.8 Development Editor 빌드, PIE 실행, 시각적 가독성, 키 매핑 충돌, 실제 렌더링 비용 및 자동 실험 회귀는 아직 검증하지 않았다. 구체적인 설치·수동 검증 절차는 `02_Experiment_Guide.md`의 마지막 절 참조.

---

## v2.4.2 이후 — 데모 간소화 패치 (2026-12-06)

- `Ravs.PlayDemo` 전용 조작 경로를 분리: R0 (Baseline), R13 (Quintic Recovery), R14 (Motion-Aware Recovery)만 Q/E로 순환, C로 카메라 전환. 기본 R14/Middle.
- 자동 손실 기본 ON: 복구가 안정된 이동 상태에서 3~7초의 무작위 대기 후 판단, 70% 확률로 손실 / 30% 정상 유지. TX/RX/BOTH 및 100/250/500/1000/1200/1500ms를 각각 균등 선택. 선택된 방향은 기존 100% burst 방식을 사용. 손실 종료 후 설정 복원 및 다음 대기; 전환 예약 중 새 손실 억제.
- 알고리즘/카메라 전환은 손실 및 보정 종료 뒤 반영. 카메라 전환은 WASD 해제도 필요. 알고리즘 전환은 Pawn 위치를 유지하며 계측 구간과 Trail을 초기화.
- 서버 Ghost 및 네 색상 Trail 상시 표시. `ravs.Demo.TrailSeconds`(기본 3초, 0.25~10초)로 최근 기록 길이를 제어, 30Hz 이하 및 시간에 비례한 점 개수 상한.
- HUD를 알고리즘, 네트워크 상태, 카메라, 세 가지 조작 안내로 축소. 전환 대기/장애 경고만 추가. 정량 데이터는 계속 저장.
- `ravs.Demo.Seed`로 선택 시퀀스 고정 가능. Output Log 및 `manual_controls.csv`에 seed/판단 번호/손실 선택/대기/Trail 시간 기록. 별도 난수 스트림으로 대기 길이와 손실 선택을 분리. 시드만으로 프레임 단위 실행을 재현하지는 못함.
- 기존 연구용 키, R0~R14 알고리즘 구현, 90회 자동 종합 실험 및 samples.csv 스키마는 유지. 기존 시각화 패치 포함 누적 배포.
- 검증 범위: 소스 차이와 설정/분기 및 ZIP 검사. UE 5.8 컴파일/PIE 검증은 미수행. 위 확률과 시간 범위는 최초 데모용 설정이며 실측 최적값 아님.

## TX Foundation — 송신 입력 손실 중심 연구 전환 (2026-12-06)

- 연구 범위: 로컬 플레이어의 이동 입력 손실(TX)로 발생하는 위치 보정의 시각적 완화. 실제 TX 발생 빈도가 RX보다 높다는 가정은 하지 않는다. RX/BOTH는 향후 일반화 실험 대상으로 유지한다.
- `Ravs.PlayDemo`의 자동 손실 방향을 TX로 고정. 판단 간격 3~7초, 손실 선택 70%, 기존 6개 지속 시간, 움직임/복구 조건, R0/R13/R14, Camera/Ghost/Trail 및 키는 유지. 예상치 못한 클라이언트/서버 손실 설정 또는 서버 부재를 확인하면 자동 주입을 중단한다. 이전 Seed와 동일 숫자를 지정하더라도 방향 RNG 호출 제거로 이전 버전의 손실 선택 순서와 일치하지 않는다.
- `Ravs.RunTxFoundation`: 독립 프로필 14 (알고리즘 R14와 무관), 6개 이동 패턴 × 3개 통신 조건 × 3개 알고리즘 × 3회 반복 = 162회. 정상 통신 54회, TX 100% burst 108회. 기존 실험 명령·알고리즘·결과/CSV 스키마를 유지한다.
- 이동 의도는 기존 Mover 클라이언트 입력 생산 경로에만 주입. 서버 입력이나 권위 위치를 직접 변경하지 않는다. 매회 새 Pawn 사용, 실제 NetDriver 설정 검증 및 복원, 스케줄 오류/입력 텔레메트리 누락/CSV 오류에서 중단.
- `RavsTxPlan.h` 독립 계획 및 `Scripts/Analysis/test_ravs_tx_plan.cpp` 추가. 신규 `tx_input_ticks.csv`에 pre-simulation callback 입력과 frame/resim을 기록하여 서버 이전 입력 유지와 로컬 입력을 비교할 수 있게 함. 기존 `samples.csv`, `trial_metrics.csv`, `matrix_summary.csv`는 스키마 유지.
- 정적 검토 및 독립 C++17 계획 테스트 통과. UE 5.8 빌드/PIE/맵의 이동 거리 및 충돌/실제 결과 미검증. 정량 실험의 카메라는 기존 원본 시점 그대로 유지. 부분 손실, 지터, 지연, RX/BOTH 확장은 이번 구현 범위에서 제외.

## Intent Probe v0.1 — 로컬 이동 의도 중심 (2026-12-06)

- 이전 TX Foundation 119/162회 결과는 잠정 결과로 보존. 정량 실험 규모 확대보다 실제 조작감 검증을 우선한다.
- `Ravs.PlayIntentProbe` 신규 독립 데모: 기존 Mover Pawn의 표시 앵커만 조작해 0.5초 동안 100cm 선행 표시를 만들고 0.8초 시점에 제거하는 인위적 보정. 실제 패킷 손실이나 Rollback, 서버 위치 이동이 아니다. 기존 Native 위치 위에서 R0(추가 보정 없음), R14(기존 캐릭터 코어만), R15(실험 후보)를 비교한다. 카메라를 Root에 연결하고 추가 RAVS 카메라 보정, Ghost/Trail/HUD 계측을 끈다. 기존 `Ravs.PlayDemo`, `Ravs.RunTxFoundation`, 최종 90회 명령은 유지.
- R15: 기존 rollback-gated residual 검출 및 오프셋 제한을 유지하되, 현재 입력 방향과 표시 위치 변화량을 기반으로 복구량을 제한한다. 예상 전진량의 40%를 보존하려는 제약을 사용하며, 최대 추가 offset 180cm, episode 0.65s 및 기존 gap/충돌 안전 제한을 우선한다. 정지, 큰 오차, 안전 강제 보정 시 역방향 움직임을 보장하지 못한다. 실제 네트워크 적용 전의 후보이며 기존 실험 프로필에서는 선택되지 않는다.
- `Tools/Ravs/intent_probe.cpp`, `run_intent_probe.py`: 3개 모드 × 4개 오차 × 3개 속도 × 2개 FPS = 72개 독립 계산 조건. 1/4 worker 출력 일치, 기존 V2.4 및 실험 계획 테스트 통과. 결과는 `Tools/Ravs/results_intent/`에 저장. UE 빌드/PIE 미검증. 병렬 UE 실험은 구현하지 않았다.


## Intent Probe v0.1.1 — 컴파일 핫픽스 (2026-12-06)

- UE 5.8 Development Editor 빌드 로그의 C2181 오류 수정: `FinishIntentProbe`의 CSV 저장 결과 분기에 중괄호를 추가하여 `UE_LOG` 매크로 확장과 `else`의 충돌을 방지한다.
- R15 계산 및 런타임 보정 로직, 실험 조건, 결과 CSV는 변경하지 않는다. `UPlayerInput::InputKey` C4996은 기존 API 사용에 따른 경고로 별도 개선 대상이다.
- 원본 패치와 파일 차이 및 ZIP 무결성 확인. UE 재빌드 및 PIE는 사용자 환경에서 확인 필요.


## Intent Probe v0.1.2 — 시각화 복구

- `Ravs.PlayIntentProbe`에서 기존 Server Ghost 및 4개 발밑 Trail을 다시 활성화. 기존 telemetry/CSV를 활성화하지 않고 post-actor tick에서 기존 DrawDemoPresentation을 재사용한다. R0/R14/R15, 보정량, 카메라, 입력, 네트워크 설정 및 독립 계산 결과는 변경하지 않는다. UE 빌드/PIE 검증은 필요하다.


## Live TX Demo 통합 (Intent Probe v0.1.3)

실제 TX Loss 데모로 통합. 인위적 Intent Probe 런타임 경로 제거. 기존 명령은 PlayDemo 별칭으로 유지. R0/R14/R15 선택, R15는 실제 Mover rollback 이벤트 사용, R14와 동일한 카메라 정책. 기존 자동 실험 계획 및 R13 보존. UE 빌드/실행 미검증.


## 2026-12-07 — 단일 TX 복구 구조로 정리 (TX-RECOVERY-CLEANUP-20261207)

이전 R0~R15 및 자동 비교 실험은 연구 이력으로만 남긴다. 현재 실행 방법 및 한계는 `05_TX_Recovery.md`를 기준으로 한다. 기존 명령과 실험용 코드는 삭제되었다. 기존 Content와 과거 결과(Saved)는 유지한다.

- `Ravs.PlayDemo` 단일 데모: WASD, C, 자동 TX Loss, 4색 Ghost/Trail.
- Mover/Network Prediction의 네이티브 60Hz 예측과 서버 시뮬레이션 유지. 데모 내 Time Dilation 비활성화, 최근 12개 입력 중복 전송, 복구 입력 버퍼 임계 2. PIE 종료 시 설정 복원.
- 소비된 입력의 sequence를 서버가 소유 클라이언트에 복제한다. ACK 정체 150ms는 입력 소비 정체 추정이며 패킷 손실 확정 신호가 아니다. ACK 진행 재개 이후 350ms 이내 실제 rollback으로 생긴 잔여 XY 오차에만 제한된 시각적 오프셋을 적용한다.
- 서버 권위 위치를 클라이언트 좌표로 대체하거나 과거 게임 판정을 뒤집지 않는다. 장시간 손실 전체 입력의 재전송·과거 시점 복구는 구현하지 않는다. 기본 엔진 보정은 손실 중에도 발생할 수 있다.
- 입력 상태머신 독립 C++17 테스트 통과. UE 5.8 컴파일/PIE, 패킷 전송 비용, 조작감 개선 여부는 미검증.


---

## 2026-12-07 — TX Display Isolation
- 손실 중 엔진 Root 보정과 표시 위치 분리. ACK 정체 시 입력 기반 평면 이동, 충돌/지면/이격 guard, 통신 복구 시 Native로 복귀.

## 2026-12-07 — 자동 검증 및 병렬 실행
- 6패턴×3조건×3반복, 새 PIE마다 초기화, 입력/위치/서버 소비 번호 CSV. 독립 프로젝트 복제 및 Worker별 27회 자동 실행(2 Worker). 결과 병합 및 임시 복사본 정리.
- Launcher Hotfix: 기록/측정/평가 완료 분리, 실패 시 보존, 읽기 전용/삭제 실패 처리. PIE Port Hotfix: uint16 공식 API로 포트 설정, readback 및 endpoint 기록, 시작/계측 실패 시 Worker 중단.

## 2026-12-07 — TX Recovery Stabilization
- ACK 정체 150→40ms, 16ms 조기 gross-step guard 및 2회 ACK 복구 확인. NP 입력 이력 12→18, 복구 추가 보정 상한 600→500cm/s, 전체 표시 속력 상한 MaxSpeed+400cm/s. 안전 fallback 유지. 분석 진단 열 추가(기존 판정 유지).

## 2026-12-07 — Camera Follow Hotfix
- CameraFollowAnchor가 최종 Display를 추적하고 SpringArm은 Pawn 이후 PostPhysics 갱신. 기존 CalcCamera 추가 보정 제거, 거리·각도·회전·충돌 정책 유지. 이동/복구 불변.

## 2026-12-07 — 프로젝트 통합 정리
- 업로드된 AIReplication.zip에 위 패치를 시간순 통합. 기존 별도 RAVS 가이드는 Legacy/Ravs로 보관. 현행 사양은 05로 통일하고 과거 이력은 보존. 미사용 비반영 C++ `IsRecovering()` 및 호출되지 않는 카메라 preset 0 백업/복구 분기 제거(1~3 동작 유지). 캐시 삭제. Blueprint 호환 클래스와 다른 연구 모듈 유지. 세부 검증은 [정리 기록](06_Cleanup_Audit.md).


---

## AMR v0.1 — 서버 입력 기반 실제 이동 복구 데모 (2026-12-07)

[07_AMR_PlayDemo](07_AMR_PlayDemo.md) 신규. 기존 시각 완화 및 카메라 유지. 최근 입력 이력 180개, owner RPC, 서버 시간 슬롯 ledger, 평면 차분 replay 및 검증, Mover InstantMovementEffect 권위 위치 반영 요청, Yellow 후보, F/G/M/R 수동 비교를 연결했다. 엔진 독립 C++ 테스트 통과, UE 빌드/PIE 미검증. 정적 평지 전용 위치 복구 후보이며 native 전체 롤백은 아니다. 기존 54회 자동 suite는 AMR OFF로 유지한다.

### AMR v0.1.1 — Presentation / Safety Diagnostics

Added side/technical/overlay views (V), visual-only server-position mesh proxy, position-sampled speed and POP trails, persistent verified target and red safety rejection marker. Kept v0.1 acceptance predicates unchanged. See `07_AMR_PlayDemo.md` for limitations and operation. UE build/PIE verification pending.

### AMR v0.1.2 — 실제 좌표와 복구 방향 표시 (2026-12-07)

SIDE 및 +150cm 월드 Y 오프셋 제거, 기본 실제 좌표 모드/TECHNICAL 전환, 근접 서버 포즈 복제본 숨김, 서버/Display 궤적 선 두께 구분, Display 전용 POP!, Yellow 목표 Capsule을 발밑 차분 보정 점선 화살표로 교체. Queued/Applied/ApplyUnconfirmed를 예정/관측된 과거/미확인 과거 표시로 분리. 안전성 정책 및 Mover 순간 이동 효과는 변경하지 않음. 기존 엔진 독립 테스트 통과, UE/PIE 검증 대기. [07_AMR_PlayDemo](07_AMR_PlayDemo.md) 최신 절 참조.

### AMR v0.2 — Progressive Input Recovery (2026-12-07)
- 동일 슬롯 차분 검증 유지, 순간이동 효과 대신 순서가 보존된 signed movement debt 및 Mover proposed velocity 결합.
- 속력 예산 55:45, 매 프레임 충돌 검증과 실제 위치 정산, Display 상대 오차 기반 양방향 시각 조정.
- 실제 위치 Trail 유지, 조건부 노란색 계획 및 하늘색 Display 속도 표시. UE 빌드/PIE 미검증; C++17 합성 테스트/ASan/UBSan 통과.
- 전체 롤백, 별도 클라이언트 Capsule 서버 과거 이동 FIFO, 동적 환경 및 게임 판정 복구 미구현. 정책 및 사용법은 [07 AMR](07_AMR_PlayDemo.md)의 v0.2 및 현행 절.


---

## AMR v0.2.1 — Cleanup & Quantitative Validation (2026-12-07)

- v0.2.1은 v0.2 알고리즘 고정 정리/계측 버전. ServerLiveVelocity, ServerObservedFrame, FTrailPoint::Speed 제거; ServerObservedVelocity는 Display pacing에 필요하여 유지. FinishAmr 로그 분기 통합, 오래된 주석 정정.
- 서버 Queue 완료/Root 위치 수렴/Display 위치 수렴 별도 관측. 기존 54회 OFF 실험과 별도로 108회 paired AMR 실험 추가.
- 루트 README 설명을 [07](07_AMR_PlayDemo.md)로 통합. [06](06_Cleanup_Audit.md) 자료 누락 상태 명시. UE 실측 미수행.

---

## 2026-12-07 — AMR Checkpoint v1 / Native 비교 및 OBS

- 기존 TX 54회 및 AMR 108회 실험 기준선과 결과를 유지. 신규 `Ravs.RunAmrCheckpoint` 14×3×2×3=252회, 1회 반복 녹화 84회. `Ravs.PlayDemo` M키는 Native/AMR 전환으로 변경. OFF에서는 자체 Display 상태 머신 및 AMR 서버 복구 OFF, Root 기반 카메라, native smoothing 및 공통 계측 유지. ON은 기존 복구 알고리즘 유지, 전환 시 Display camera offset 복원.
- 외부 실행기, 실제 입력 슬롯 확인, 카메라 계측, OBS v5 파일 handshake/FFmpeg 비교 영상, 전용 분석기 추가. [08 실행 및 설치](08_AMR_Checkpoint_OBS.md). 엔진 독립 테스트 및 합성 영상 변환 통과, UE 5.8/OBS 실기 미검증. 실제 성능 결과 없음.
