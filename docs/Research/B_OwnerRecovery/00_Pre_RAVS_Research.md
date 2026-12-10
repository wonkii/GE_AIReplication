# RAVS 이전 연구 및 기준선 기록

> 선행 연구 역사 기록. 과거 `/Game/YHJ/` 등의 경로와 명령은 당시 환경이며 현행 실행은 [실험 가이드](02_Experiment_Guide.md)를 참고한다.

> 현재 기준(2026-12-07): [단일 TX Loss 완화](05_TX_Recovery.md). 아래 기존 기준일/버전과 명령은 당시 이력이며, 01~04의 마지막 추가 절 및 05가 현행이다.


기준일: 2026-12-06 · 기준 구현: v2.4.2 · 다음 개발: v3.0 (계획)

**관리 규칙 (누적형)**: 기존 버전 내용은 삭제하거나 최신 내용으로 덮어쓰지 않는다. 새 버전이 나오면 파일 끝에 `## vX.Y.Z — 제목`을 추가하고, 그 아래 `### 변경 사항 / 검증 / 결정` 등 필요한 항목을 작성한다. 오기 수정은 해당 버전 아래 정정 근거를 남기거나 최신 버전의 정정 항목에 기록한다. 구현, 실측, 오프라인, 제안 및 미검증을 명시한다. 원본 문서에 적힌 과거 시점의 미검증/예상/권장 문구는 당시 상태를 나타내며 최신 상태와 혼동하지 않는다. 원본의 프로젝트 상대 경로는 프로젝트 루트 기준이며, 이 통합 파일의 위치에서 링크가 직접 연결되지 않을 수 있다.

초기 LocalRubberband의 재현, CMC/Mover 비교, 원인 규명 및 설계 문서 원문을 단계별로 통합한다. B(체감 완화) 문서는 별도 선행 연구로 보존한다. 이후 RAVS의 버전별 변경은 01~04를 사용한다.

관련 문서: [01 RAVS 개발 및 알고리즘 변경 이력](01_Development_History.md) · [02 RAVS 실행 및 실험 가이드](02_Experiment_Guide.md) · [03 RAVS 실험 결과 및 검증 이력](03_Experiment_Results.md) · [04 RAVS 연구 계획 및 후속 개발 이력](04_Research_Roadmap.md)

## RAVS 이전 — LocalRubberband 연구 단계 01~15

> 원본은 `AIReplication.zip`의 `docs/Research/B_OwnerRecovery/`이다. 단계별 문서에는 당시의 계획, 설정, 관측 및 검증 한계가 섞여 있다. 당시의 IA-CS 가칭이나 목표를 이후 RAVS의 확정 사양으로 해석하지 않는다.

### 단계 01 · `README.md`

> 원본: `docs/Research/B_OwnerRecovery/README.md`

#### 본인 캐릭터 러버 밴딩 연구 — 1단계 Baseline

##### 현재 프로젝트(SCB) 후속 단계
- 4단계 — 수동 조작 관찰 레벨 생성 및 사용 (당시 문서: `04_ManualLab.md`; 현행 ZIP에 없음)
- 5단계 — Mover Plugin 참고 완화 연구 계획 (당시 문서: `05_MoverMitigationPlan.md`; 현행 ZIP에 없음)
- 아래 1단계 문서는 초기 YHJ 경로 기준의 이력이다. 현재 첨부 프로젝트는 SCB 경로이며 자동 실험은 03_OneClick.md (당시 문서: `03_OneClick.md`; 현행 ZIP에 없음)의 실제 `Scripts/LocalRubberband/RunLocalRubberband.py`를 사용한다. 신규 수동 레벨에는 4단계 절차만 적용한다.

##### 범위 및 보존 원칙
- 기존 `Lv_Rubberband`, BP, `Rubberband/`, `rb.*`, 원격 분석 스크립트 및 설정은 변경하지 않는다.
- 새 레벨 `/Game/YHJ/LocalRubberband/Lv_LocalRubberband`를 기존 레벨의 템플릿으로 생성한다. 기존 캐릭터와 GameMode BP를 복제한 후 신규 C++ 부모 및 기본 Pawn을 지정한다.
- 새 `LocalRubberband/` 클래스, `lrb.*` 명령어, `Saved/Experiments/LocalRubberband/`, 별도 분석 스크립트. 저수준 CSV writer(FSharpRecordingFiles) 및 공통 기반 캐릭터만 재사용한다.
- UE의 서버 권위 이동, 예측, 보정, 미승인 입력 재실행은 수정하지 않는다. 완화 알고리즘은 아직 추가하지 않는다.

##### 설치 / 에디터 설정 (UE 5.8)
1. 압축을 새 폴더에 해제한다. 기존 작업 트리에 적용할 경우 새 파일만 복사한다. 원격 프로젝트 원본은 보존한다.
2. `GE_AIReplication.uproject` 프로젝트 파일을 생성한 뒤 IDE에서 `GE_AIReplicationEditor` Development Editor 빌드. 에디터를 재시작한다. 기존 프로젝트 요구 플러그인과 SDK는 동일하다.
3. 에디터에서 모든 기존 변경을 저장하고 PIE를 종료한다. Python Editor Script Plugin(기존 uproject에 활성화됨)과 Editor Scripting Utilities 사용 가능 여부를 확인한다. Output Log의 Python 모드에서 다음을 실행한다.
   ```python
   import unreal, os
   exec(compile(open(os.path.join(unreal.Paths.project_dir(), 'Scripts/SetupLocalRubberband.py'), encoding='utf-8').read(), 'SetupLocalRubberband.py', 'exec'))
   ```
   또는 File > Execute Python Script에서 `Scripts/SetupLocalRubberband.py` 선택. 스크립트는 새 경로에만 작성하며 기존 대상이 있으면 덮어쓰지 않는다.
4. 새 레벨을 열고 World Settings > GameMode Override가 `BP_LocalRubberbandGameMode`, Default Pawn이 `BP_LocalRubberbandCharacter`인지 확인한다. 새 캐릭터의 부모가 `ALocalRubberbandCharacter`, CMC가 `ULocalRubberbandMovementComponent`, InputScript가 `ULocalRubberbandInputScriptComponent`인지 확인한다. 기존 레벨과 지형, PlayerStart, Mesh, AnimBP, InputAction, Capsule 크기, CMC 기본값, SpringArm/Camera 설정을 비교한다. 기존 BP에서 입력 패턴과 핵심 이동 값을 복사하도록 스크립트를 작성했다. BP 재부모화 시 엔진이 일부 상속 컴포넌트 설정을 초기화할 수 있으므로 차이는 신규 BP에서만 복원한다.
5. **스크립트 실패 시** 원본을 수정하지 말고 Content Browser에서 기존 BP 두 개를 Duplicate하여 새 폴더에 이름을 지정하고, 새 캐릭터의 Class Settings > Parent Class를 LocalRubberbandCharacter로 변경하여 Compile. CMC/스크립트 타입이 잘못된 경우 신규 native class에서 새 BP를 생성해 기존 Mesh, AnimBP, 입력, 이동, 카메라 설정을 복사한다. 기존 레벨을 열고 File > Save Current Level As로 신규 경로에 저장한 뒤 신규 레벨에서만 GameMode Override 지정. 부분 생성된 신규 에셋은 검토 후 삭제하거나 수동 완료한다. 기존 맵/Blueprint에 대해서는 절대 재부모화나 저장 변경을 수행하지 않는다.
6. 이 단계는 PIE 전용이다. 패키징은 새 맵이 실제로 만들어진 후 별도로 MapsToCook에 추가한다(기존 Config는 변경하지 않음).

##### 실험 실행
- PIE: Play As Client, Run Under One Process, Number of Players=2(기존 연구와 동일한 실행 부담을 유지하려는 경우). 두 번째 클라이언트는 입력하지 않는다. 최소 구성은 1명. Dedicated server가 같은 에디터 프로세스에 있어야 한다. 에디터 기본 네트워크 에뮬레이션을 비활성화하고, 기존 실험과 동일한 FPS/Tick/초기 시작 위치를 확인한다.
- 새 캐릭터가 정상 스폰되고 PlayerState가 동기화된 뒤, 움직일 클라이언트 창에서만 `~` 콘솔 명령을 실행한다. 키보드/마우스 입력을 추가하지 않는다. 기존 `rb.*` 명령은 사용하지 않는다.

| 조건 | 단방향 지연(ms) | 손실(%) |
|---|---:|---:|
| N0 | 0 | 0 |
| L100 | 100 | 0 |
| L200 | 200 | 0 |
| L300 | 300 | 0 |
| J50-150 | 50–150 | 0 |
| J100-300 | 100–300 | 0 |
| L200-P3 | 200 | 3 |

`In` = 서버 → 소유 클라이언트(기존 원격 실험과 수신 방향 동일), `Out` = 소유 클라이언트 → 서버, `Both` = 양방향 각각 적용(RTT에 더해지는 지연은 달라짐). UE 수신/송신 에뮬레이션 코드 경로가 다르므로 별도 조건으로 처리한다. 지정 수치는 설정값이며 실측 RTT/지터가 아니다. 손실 난수 시드는 통제하지 않는다.

###### 순서
1. `lrb.Run N0 In 1` — 정상 기준선 및 로그 생성 확인.
2. `p.NetShowCorrections 1` (선택) — UE 보정 시각화.
3. `lrb.Run N0 In 1 200` — 1초 후 로컬 위치만 +X로 200cm 옮기는 합성 교정 실험. 50~600cm, N0 전용. 주입 이벤트를 별도로 기록하며 실제 교정 발생은 로그에서 확인한다. 입력 재전송 및 서버 수용 정책에 따라 보정이 없을 수도 있다. 합성 주입 자체는 러버 밴딩이 아니므로 해당 프레임을 성과로 세지 않는다.
4. `lrb.Batch N0,L100,L200,L300,J50-150,J100-300,L200-P3 In 3` — 기존과 같은 7조건, 기본 3루프. 우선 수신 장애만 비교.
5. 동일 목록을 `Out`, `Both`로 각각 실행한다. `lrb.Stop`은 해당 클라이언트에서 취소하고 원래 네트워크 설정 복원.
6. 반복 실험은 fresh PIE로 같은 시작 위치에서 수행하는 편이 가장 엄밀하다. Batch는 기존 ReturnHome 패턴을 사용하므로 각 조건 사이에 초기 위치를 강제 리셋하지 않는다(조건별 초기 위치 기록). 순서 효과를 피하려면 단일 `lrb.Run`으로 조건 순서를 교차시키고 반복한다.

이동 스크립트 기본 단계는 기존과 동일: 2초 직진, 1초 정지, 1.5초 90도, 1.5초 반전, 0.5초 정지, 0.4초 지그재그 6회, 1.2초 전방 점프, 1초 정지, 최대 8초 ReturnHome, 1초 Rest. ReturnHome은 도착하면 조기 종료한다. Batch는 1.5초 안정화, 0.5초 기록 선행, 1초 꼬리 기록, 1초 조건 간 휴지를 둔다.

##### 데이터 / 분석
`Saved/Experiments/LocalRubberband/<BatchId>/<Condition>/` 아래 조건 메타데이터, local/server 샘플, local 교정 콜백, local replay 그룹, 입력 단계 로그, 종료 상태가 생성된다. PlayerId로 동일 캐릭터만 추적하며 다른 캐릭터의 분석은 하지 않는다.
- `local_samples.csv`: Capsule, 원본 Mesh 위치, 기본 Mesh 오프셋 제거 Visual 위치, 속도, 이동 모드, 실제 PlayerCameraManager 위치·회전(월드 tick 시점 캐시, 렌더링 정확한 프레임은 아님), Frame/HostTime/추정 ServerTime.
- `local_corrections.csv`: native OnClientCorrectionReceived 시점의 위치와 서버 교정 목표, move timestamp, base-relative 표시, 서버 모드, saved move 수. 서버 목표는 과거 입력 시간 또는 base-relative 좌표일 수 있어 현재 위치와 단순 거리 비교하지 않는다.
- `local_replays.csv`: 첫 콜백 전 위치, replay 직전 위치, replay 이후 위치, 실제 순위치 변화 `NetShiftCm`, 연결되는 콜백 ID 구간. 여러 교정이 한 replay에 합쳐질 수 있다. 이 값은 Capsule의 변화이며 화면상 실제 후퇴 거리와 동일하지 않다.
- `local_script.csv`: 입력 단계와 합성 오차 주입 시점/성공 여부. 합성 조건은 별도 이름으로 저장한다.
- `*_status.txt`: Completed + WriterHealthy=1 확인. 미완료 또는 샘플 부족은 제외한다. `local_replays.csv`가 빈 경우에도 교정 콜백 자체가 없을 수 있으므로 오류로 단정하지 않는다.

```bash
python Scripts/Analysis/local_rubberband_metrics.py Saved/Experiments/LocalRubberband --output Saved/Experiments/LocalRubberband/local_summary.csv
```
분석은 교정 콜백 수, replay 그룹 수, 미연결 콜백 수, 순위치 변화 P95/max, Capsule/Visual/Camera의 인접 샘플 이동 P95/max를 계산한다. 인접 샘플 이동은 정상 이동과 카메라 조작까지 포함하며 곧바로 러버 밴딩 횟수로 해석할 수 없다. 실제 교정 이벤트 주변과 합성 주입 시점을 분리한 영상/프레임 분석은 후속 단계이다. `HostTime`은 동일 PC의 단조 시계, `ServerTime`은 추정 시간이다. 서로 다른 시점의 서버/클라 위치를 단순 비교하지 않는다.

##### 검증 상태 / 다음 단계
- 생성물은 소스와 에디터 생성 스크립트이다. UE 5.8 빌드, 에디터 에셋 생성, 실제 네트워크 주입 및 서버 교정, 화면 프레임 재현은 이 환경에서 검증할 수 없었다. 새 `.umap`/`.uasset` 바이너리는 에디터에서 생성해야 한다.
- 정상 조건에서 로그와 PlayerId, 스크립트 단계, 카메라 유효성 확인 → 합성 오차에서 native 콜백과 replay 기록이 나타나는지 확인 → 실제 조건 배치 실행 → 보정 시점 전후 영상/시각적 지표 검증 → 완화 설계.
- 기준선에서 러버 밴딩이 없으면 해당 조건은 정상적인 결과다. 특정 조건에서 보정이 없다면 지연만으로는 로컬 예측 오류를 유발하지 않았을 수 있다. 필요한 경우 이전 RecoveryLab의 짧은 연속 손실을 신규 연구에 별도로 추가한다. 이번 단계에서는 추가 완화 알고리즘 또는 연속 손실 실험을 구현하지 않았다.

### 단계 02 · `02_Reproduction.md`

> 원본: `docs/Research/B_OwnerRecovery/02_Reproduction.md`

#### LocalRubberband 2단계 — 러버 밴딩 재현 및 보정 중심 Baseline 분석

##### 적용 범위
이 패치는 `LocalRubberband_Baseline_Addon.zip` 적용 이후에 사용한다. 프로젝트 루트에 덮어쓰고 에디터를 종료한 상태로 Development Editor 빌드 후 다시 실행한다. 기존 `Lv_LocalRubberband` 생성 및 PIE 설정은 1단계 README를 따른다. 원격 레벨, `Rubberband/`, `rb.*`, 기존 분석 스크립트는 변경하지 않는다. 신규 완화 알고리즘은 포함하지 않는다. 기존 레벨 생성이 안 됐다면 먼저 1단계 절차를 완료한다.

##### 실험 순서
기존과 동일한 맵, BP 이동 설정, 입력 스크립트, 서버 설정 및 클라이언트 수(2)를 유지한다. 두 번째 클라이언트는 유휴 상태로 둔다. 기본 에디터 네트워크 에뮬레이션을 끄고, 움직이는 클라이언트 창에서만 명령어를 입력한다. 단일 프로세스 PIE, Play As Client. 각 명령은 이전 실행이 완료된 뒤 실행한다. 각 독립 반복은 fresh PIE로 동일 시작 위치에서 실시하는 것을 권장한다.

###### 1. 정상 및 합성 보정 확인
```
lrb.Run N0 In 1
lrb.Run N0 In 1 200
```
`p.NetShowCorrections 1`은 선택 사항이다. 합성 오차는 실제 네트워크 현상이 아니며 주입 프레임과 교정 프레임을 구분한다. 교정이 없더라도 로그를 확인한다. 엔진 교정 정책에 따라 보정이 발생하지 않을 수 있다.

###### 2. 기존 연구와 동일한 조건 (주 실험)
```
lrb.Batch N0,L100,L200,L300,J50-150,J100-300,L200-P3 In 3
```
기존 7개 설정값과 수신 방향을 유지한다. `3`은 한 조건에서의 자동 입력 3루프이며 독립 실행 3회가 아니다. 각 조건은 독립 반복 5회 이상을 초기 권장값으로 한다(확정 기준 아님). 기존과 같은 반복 횟수가 정해져 있다면 그것을 따른다. 기본 배치 순서와 설정은 변경하지 않았다. 결과는 원격 실험과 합치지 않는다.

###### 3. 로컬 전용 추가 스트레스 실험 (별도 집계)
기존 7개 조건에서 교정이 드물거나 발생하지 않을 때 추가한다. 정상 상태에서 자동 입력 시작 약 0.75초 후 선택한 방향의 손실 설정을 100%로 바꾸고, 지정 시간 후 정상으로 되돌린다. 접속 종료가 아니다. 한 실행에서 한 번만 주입한다. B2000은 첫 직진 이후 정지 구간까지 걸칠 수 있다. 타이머 및 프레임 때문에 실제 설정 유지 시간은 목표와 달라질 수 있고, 이미 큐에 있던 패킷의 전달이나 실제 패킷 손실은 별도로 검증해야 한다.

| 추가 조건 | 연속 손실 목표 |
|---|---:|
| B500 | 500ms |
| B1000 | 1000ms |
| B2000 | 2000ms |

```
lrb.Batch B500,B1000,B2000 Out 1
lrb.Batch B500,B1000,B2000 Both 1
```
필요하면 `In`도 별도 실행한다. `Out`은 이동 요청, `In`은 승인/보정 수신, `Both`는 양쪽을 방해한다. 이 추가 조건은 원격 연구의 기존 7개 조건을 대체하지 않는다. 취소는 `lrb.Stop`(실행 클라이언트에서). 정상 종료/취소 시 원래 에뮬레이션 설정으로 복구한다. PIE 종료나 예상치 못한 엔진 장애 후에는 새 PIE를 시작하고 설정을 확인한다.

##### 결과 분석
프로젝트 루트에서 실행:
```
python Scripts/Analysis/local_rubberband_events.py Saved/Experiments/LocalRubberband --output Saved/LocalRubberbandAnalysis
```
기존 `local_rubberband_metrics.py`도 계속 사용 가능하다. 새 분석 도구는 기존 1단계 로그와 호환되며 기존 원격 데이터를 읽지 않는다(입력 폴더를 LocalRubberband로 제한할 것).

- `runs.csv`: 완료 여부, 교정 콜백 수, replay 그룹, 연결되지 않은 콜백, 목표/관측 burst 시간, 샘플 기반 보정 주변 최대 위치 변화 등. `BurstObservedMs`는 로그의 설정 전환 시점 간격이며 실제 패킷 측정값이 아니다.
- `events.csv`: 첫 교정 콜백부터 replay 그룹 종료 후 250ms까지의 구간. Capsule, 기본 오프셋을 제거한 Visual, Camera의 연속 프레임 샘플 변화량과 샘플 간 속도 최댓값. `--tail-ms`로 변경 가능하나 비교 시 고정한다. 정상 이동도 포함한다.
- `UsableWindow=1`: 완료된 실행, 구간 전후 샘플 존재, 다른 교정 구간 및 합성 주입 프레임과 겹치지 않음, 유효한 연속 프레임 쌍 확보 및 구간 내 검출된 샘플 누락 없음. 이 조건을 충족하지 않는 구간도 진단용으로 저장하되 집계에서 제외한다. `WindowCovered`는 구간 양끝을 샘플이 감싼다는 뜻이지 실제 렌더 프레임 완전 기록을 보장하지 않는다.
- `CorrectionCallbacks=0`은 해당 로그에 native 교정 콜백이 없다는 뜻이다. 시각적 문제가 없었다는 뜻은 아니다. `UsableWindows=0`일 때 보정 주변 최대 이동 값은 빈 값으로 유지한다.
- 기존 Recorder의 `Visual`은 Mesh 기본 오프셋을 제거한 값이고, Camera는 PlayerCameraManager 캐시 샘플이다. 이 수치들을 실제 영상의 러버 밴딩 횟수나 화면상의 픽셀 변화로 단정하지 않는다. 영상 또는 프레임 계측 확인이 필요하다.
- `ReplayShiftCm`은 최초 교정 전 Capsule 위치와 재실행 이후 Capsule 위치의 차이로, 과거 서버 목표 위치와 현재 클라이언트 위치의 단순 차이를 사용하지 않는다.

##### 검증 및 단계 완료 기준
1. UE 빌드 및 레벨 스폰 성공.
2. 정상 실행 로그의 `Complete=1`, 샘플과 입력 단계 확인.
3. 합성 또는 추가 손실 조건에서 native 보정 콜백 및 replay 기록, 실제 조작 화면에서의 후퇴/튐 확인. 합성 주입 자체는 러버 밴딩으로 계산하지 않는다.
4. 기존 7조건의 독립 반복 완료 및 동일한 측정 기준 적용. 교정이 없었던 실행도 기록한다.
5. 기존 원격 레벨 및 분석이 영향을 받지 않았는지 확인.

이 패치 제작 시 Python 합성 CSV 테스트 6개를 통과했다. UE 에디터/빌드/PIE 실행은 검증하지 못했고, 실험 결과 데이터도 아직 없다. 0.75초 트리거, 250ms 분석 구간, 추가 손실 조건은 초기 제안값이다. 다음 단계는 실제 `Saved/Experiments/LocalRubberband` 로그 및 필요하면 영상을 분석하여 완화 알고리즘의 설계 근거를 확보하는 것이다.

### 단계 03 · `03_OneClick.md`

> 원본: `docs/Research/B_OwnerRecovery/03_OneClick.md`

#### LocalRubberband — 원클릭 Baseline 실험

##### 적용
현재 AIReplication.zip의 SCB 구조를 기준으로 한 신규 파일 3개만 제공한다. 프로젝트 루트에 압축 해제한다. 기존 C++ 소스, 맵, BP, 원격 실험, 기존 분석 스크립트는 바꾸지 않는다. `SetupLocalRubberband.py`를 다시 실행하지 않는다. 이미 빌드되어 있는 LocalRubberband C++ 클래스 및 Stage 2의 lrb.Run 명령이 필요하다. 이번 패치 자체에는 재빌드가 필요 없다.

##### 처음 한 번 확인
- 에디터에서 Save All을 하고 PIE를 종료한다. Python Editor Script Plugin을 활성화한다. EditorLevelLibrary가 없으면 Editor Scripting Utilities를 활성화한 후 재시작한다.
- Play 옵션: Play As Client, Number of Players 2, Run Under One Process ON, Enable Network Emulation OFF, Spawn Player At Default Player Start. 기존과 동일한 FPS/서버 Tick 설정 유지. 자동 실험 동안 입력 및 Play 설정을 변경하지 않는다.
- 이 스크립트는 기존 PIE 설정을 사용한다. Python에서 설정 접근이 제한될 수 있으므로 위 옵션을 사전에 설정한다. 실행 시 실제 월드 구성(서버 1+클라이언트 2)을 검사하고 불일치 시 중단한다. 네트워크 에뮬레이션 설정은 읽을 수 있을 때만 검사한다.

##### 실행
UE 에디터의 일반 편집 상태에서 File > Execute Python Script로 `Scripts/LocalRubberband/RunLocalRubberband.py`를 선택하거나 Output Log의 Cmd 모드에서:

```
py "C:/Unreal Projects/GE_AIReplication/Scripts/LocalRubberband/RunLocalRubberband.py"
```

자동으로 기존 `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberband`를 열고, Clean BP/CMC/InputScript 및 GameMode Default Pawn을 검사한다. 맵의 실제 스폰도 검사한다. 기존 에셋을 생성/복제/저장하지 않는다. 맵 전환 전에 미저장 파일이 있으면 중단한다. Slate post-tick 콜백으로 진행하므로 에디터를 막는 sleep 루프는 사용하지 않는다. 각 조건은 새 PIE 세션으로 실행하며 첫 번째 클라이언트 월드(이름 순 정렬)를 자동 선택하고 `lrb.Run`을 호출한다. 두 번째 클라이언트는 자동 입력하지 않는다. 각 조건의 새 로그 폴더 및 양측 완료 파일을 확인하고 종료 후 다음 세션을 시작한다. 맵의 PlayerStart 배정은 엔진에 맡기며 같은 초기 좌표를 강제로 보장하지 않는다. `InitialClientLocation`을 결과에 기록한다.

##### 기본 계획 (15개 PIE 실행)
- Smoke: N0 In 1회(1루프)
- Synthetic: N0 In 1 200 (인위적인 200cm 위치 오차; 별도 분류)
- Common: N0,L100,L200,L300,J50-150,J100-300,L200-P3 각각 In 3루프 (7개)
- Burst: B500,B1000,B2000 각각 Out/Both 1루프 (6개, 별도 분류)

`RunLocalRubberband.py` 상단의 `INDEPENDENT_REPEATS`(기본 1), `COMMON_LOOPS`(기본 3), `INCLUDE_BURSTS`(기본 True)로 조절한다. `INDEPENDENT_REPEATS`는 Common과 Burst에만 적용한다. 반복 1회는 기능 점검이며 통계적 성능 검증이 아니다. 각 실험에서 보정이 없더라도 정상 완료로 취급한다. 실험을 강제로 성공 처리하지 않는다. 보정 콜백은 시각적 러버 밴딩 횟수가 아니다. 실제 패킷 도착 패턴/카메라 화면 녹화는 검증하지 않는다.

##### 출력
- 원본: `Saved/Experiments/LocalRubberband/<기존 C++ BatchId>/<condition>`
- 분석: `Saved/LocalRubberbandAnalysis/Auto/<timestamp_id>/`
  - `plan.json`: 실행 계획
  - `runs.csv`: 기존 Stage 2 분석 + 단계/반복/초기 위치/플레이어 정보
  - `events.csv`: 보정 이벤트별 분석
  - `status.json`: COMPLETED/ABORTED/INCOMPLETE, 완료 수, 보정 관측 실행 수 및 원본 경로
- 같은 Auto 폴더 아래 `<timestamp_id>.zip`: 이번 실행의 분석 및 원본 로그만 수집한 업로드용 파일.

기존 원격 데이터와 이전 Local 실행은 분석 대상에 포함하지 않는다. 분석 시 Common/Synthetic/Burst를 구분한다. 에디터 종료 등으로 스크립트 자체가 종료되면 ZIP이 없을 수 있으나 이미 저장된 원본/중간 결과는 유지된다.

##### 중단 및 오류
PIE를 Stop하면 실행 도중 자동화가 중단된다. 세션 사이에도 취소하려면 에디터 Output Log Cmd에서:
```
py import builtins; builtins._local_rubberband_one_click_runner.cancel_requested = True
```
자동화는 자신이 시작한 세션만 종료하며, 가능한 경우 `lrb.Stop`으로 네트워크 설정을 복구한다. 오류/타임아웃/미완료 로그가 있으면 다음 조건을 무리하게 시작하지 않는다. 실제 완료 상태와 에러를 Output Log에서 `[LRB Auto]`로 검색한다. 분석 모듈이 정상 완료로 판단하지 못한 경우 ABORTED로 종료하며 이전 결과를 보존한다. 자동 PIE 시작 및 대상 월드 명령 전달은 UE 5.8 API 사용을 전제로 한다. UE 실행 검증은 수행하지 않았으며, API가 다르게 작동하는 경우 로그를 통해 수정이 필요할 수 있다.

##### 검증
Python 문법 검사 및 기존 Stage 2 테스트 6개 + 신규 모의 자동화 테스트 4개를 실행했다. 실제 에디터, C++ 빌드, PIE 및 시각적 러버 밴딩 재현은 미검증이다. 신규 테스트는 프로젝트 루트에서 다음과 같이 실행할 수 있다.
```
python -m unittest discover -s Scripts/Analysis -p 'test_local_rubberband_*.py'
```

### 단계 04 · `04_ManualLab.md`

> 원본: `docs/Research/B_OwnerRecovery/04_ManualLab.md`

#### 4단계 — 직접 조작 러버밴딩 관찰 레벨 (CMC Baseline)

##### 목적과 범위
직접 움직이는 자신의 캐릭터(Autonomous Proxy)에서 보정이 발생할 때 후퇴, 튐, 카메라 변화 및 조작감을 확인한다. 기존 자동 반복 실험과 분리한다. 서버 권위, CMC 예측·보정·입력 재실행은 그대로 유지한다. 이번 단계에는 Mover 이식이나 완화 알고리즘은 없다.

- 새 레벨: `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandManual` (에디터에서 생성)
- 템플릿: 첨부 프로젝트의 `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberband`. 기존 지형·PlayerStart 및 GameMode를 재사용하고 Enemy는 추가하지 않는다.
- 기존 `BP_LocalRubberbandGameMode` → `BP_LocalRubberbandCharacter_Clean` 재사용. BP를 재부모화하지 않는다. 수동 입력을 막거나 자동으로 입력 스크립트를 시작하지 않는다.
- 수동 기록: `Saved/Experiments/LocalRubberbandManual/` (기존 `LocalRubberband` 자동 분석과 분리).
- 수동 실험 코드는 에디터의 네트워크 테스트 지원 빌드 및 새 레벨의 PIE 클라이언트에서만 활성화한다. 전역 `Config`, `.uproject`, 기존 맵/BP 및 `lrb.Run/Batch`는 변경하지 않는다.

##### 1. 설치 및 레벨 생성 (UE 5.8)
1. 에디터를 종료한다. 전체 수정본은 새 폴더에 풀고, 패치만 사용하는 경우 기존 `GE_AIReplication.uproject`가 있는 루트에 덮어쓴다(작업 트리 백업 권장). 기존 요구 플러그인과 SDK는 유지한다.
2. `GE_AIReplicationEditor` / Development Editor를 빌드하고 에디터를 실행한다. Hot Reload만으로 대체하지 않는다.
3. Save All, PIE 종료. File > Execute Python Script로 `Scripts/LocalRubberband/SetupManualLevel.py`를 실행한다. 또는 Output Log의 Cmd 모드에서 프로젝트 경로에 맞춰 `py "C:/Project/Scripts/LocalRubberband/SetupManualLevel.py"`를 실행한다.
4. 새 맵이 열리면 World Settings > GameMode Override가 `BP_LocalRubberbandGameMode`, Default Pawn이 `BP_LocalRubberbandCharacter_Clean`인지 확인한다. 기존 맵과 PlayerStart, 바닥 및 장애물이 동일한지 확인한다. 재실행 시 기존 새 맵을 열 뿐 덮어쓰지 않는다.
5. 생성 실패 시 원본 맵을 열어 File > Save Current Level As에서 `Content/SCB/LocalRubberband/Lv_LocalRubberbandManual.umap`으로 저장한 후 새 맵의 GameMode만 확인/수정한다. 기존 BP나 원본 맵은 변경하지 않는다.

이 배포에는 UE에서 저장한 신규 `.umap` 바이너리가 포함되지 않는다. 위 생성 작업이 필요하다. 에디터 Python API는 UE 5.8 공식 `LevelEditorSubsystem.new_level_from_template`를 사용한다.

##### 2. PIE 설정
- Number of Players = **1**, Net Mode = **Play As Client**, Run Under One Process = ON. 보이는 클라이언트 한 명과 숨겨진 Dedicated Server 한 대 구성이다. Listen Server/Standalone에서는 실험이 시작되지 않는다.
- Enable Network Emulation = OFF (수동 도구가 클라이언트 설정을 직접 적용), Spawn Player At Default Player Start. 기존 FPS/Tick 설정 유지.
- Play 후 클라이언트 창을 클릭하고 스폰/PlayerState 동기화를 기다린다. WASD/마우스/Space가 작동하는지 확인한다. 기존 캐릭터 BP의 입력 매핑을 사용한다.
- 선택: 콘솔(`~`)에서 `p.NetShowCorrections 1` 및 `p.NetCorrectionLifetime 4`(해당 CVar가 존재하는 경우). 보정 디버그 시각화를 켠다. 종료 시 `p.NetShowCorrections 0`과 이전 lifetime 값으로 복구한다. 이는 엔진 전역 디버그 설정이므로 다른 PIE 창에도 표시될 수 있다.

##### 3. 직접 체험
| 키 (키보드 상단 숫자) | 동작 |
|---|---|
| WASD / Mouse / Space | 기존 이동, 시점, 점프 |
| 6 | 정상 네트워크 N0 / Out 기록 시작 |
| 7 | 지상에서 클라이언트 위치만 이동 방향으로 최대 200cm 합성 오차 주입 |
| 8 | 선택한 방향 100% 패킷 손실을 1000ms 동안 적용 후 복원 |
| 9 | 기록 종료 및 원래 네트워크 설정 복원 |

키 7/8은 **6으로 기록을 시작한 뒤**, 한 세션에 둘 중 하나만 실행 가능하다. 각각 별도의 세션에서 비교한다. 7은 현재 수평 이동 방향(정지 시 캐릭터 전방), sweep으로 충돌을 검사하므로 실제 주입 거리는 더 작을 수 있다. 합성 오차 자체의 순간이동과 이후 서버 보정은 서로 다른 사건이며 보정은 보장되지 않는다. 키가 입력되지 않으면 아래 콘솔 명령을 사용한다. 게임 창 포커스와 BP 입력 매핑 충돌 여부를 확인한다.

###### 추천 첫 실험
1. 6 → 평지에서 자유롭게 직진/정지/회전/점프 → 9 (정상 기준선).
2. 6 → 평지에서 W를 누른 상태로 7 → W를 계속 누른 채 수 초 관찰 → 9. 이후 정지 중, 방향 반전 중에도 각각 새 세션으로 반복한다.
3. 6 → W로 이동하면서 8 → 방향을 바꾸거나 직진 유지 → 손실 해제 후 충분히 관찰 → 9.
4. 지연/지터/손실 설정으로 이동한다. 명령을 실행하고 콘솔을 닫은 뒤 자유 조작한다. 각 조건 사이 9로 종료한다. 재현성 있는 비교는 fresh PIE와 동일한 시작 위치에서 수행한다.

```
lrb.ManualStart N0 Out
lrb.ManualInject 300
lrb.ManualStop
lrb.ManualStart N0 Both
lrb.ManualBurst 500
lrb.ManualStop
lrb.ManualStart L200-P3 Both
lrb.ManualStop
```
명령은 예시 순서이며 각 Start 이후 실제로 조작하고, BurstEnd 메시지와 보정 관찰 후 Stop한다. 콘솔로 주입하면 조작이 중단될 수 있으므로 기본값 실험은 단축키를 권장한다.

- 프로필: `N0`, `L100`, `L200`, `L300`, `J50-150`, `J100-300`, `L200-P3`. 기존과 같은 단방향 ms/손실률 설정. `In`=서버→클라이언트, `Out`=클라이언트→서버, `Both`=양방향 각각. 기본 Out.
- 합성 오차 50–600cm, 연속 손실 100–2000ms, 각각 N0에서만 한 번 허용. 50ms 타이머로 복원하며, 지연 설정/실제 패킷 관측값은 다르다. 이미 큐에 있던 패킷도 전달될 수 있다.
- 세션 중복 시작 방지, 서버 Pawn/PlayerId 일치 확인, 양쪽 기록기 점검, 정상 종료·취소 시 설정 복원. PIE 종료 중에는 미완료로 기록될 수 있다. 손실 중 9를 누르면 취소 처리된다. 다음 PIE에서 설정이 초기화되었는지 확인한다.

##### 4. 기록과 해석
세션별 `manual_session.txt` (프로필/방향/PlayerId), `local_samples.csv`, `server_samples.csv`, `local_corrections.csv`, `local_replays.csv`, `local_script.csv`, `local_status.txt`, `server_status.txt` 생성. 기존 Recorder를 그대로 사용하므로 파일의 의미는 1단계 (당시 문서: `README.md`; 현행 ZIP에 없음)와 같다. `ManualStart`, `ManualStop`, `SyntheticDesync`, `ManualInjectionRequestedCm`, `ManualBurstRequestedMs`, `BurstStart/End` 이벤트를 `local_script.csv`에 기록한다. 자동 입력 단계가 아닌 수동 이벤트 마커다.

- `Reason=Completed` 및 `WriterHealthy=1` 양쪽 확인. native correction callback과 replay 행이 나타났는지 확인. 빈 correction 로그는 실제 보정이 없었을 수 있다는 의미이지 실패 확정이 아니다.
- 보정 전후 영상을 함께 기록하고, 합성 오차 주입 프레임은 실제 보정의 튐으로 세지 않는다. `NetShiftCm`은 replay 그룹의 순 Capsule 이동이며 화면상 후퇴 거리와 다르다.
- 수동 입력 경로가 기록/고정되지 않으므로 통계적 비교의 독립 반복은 기존 자동 레벨에서 별도 수행한다. 현재 분석 스크립트는 `condition.txt` 자동 실행용이다. 수동 로그는 의도적으로 `manual_session.txt`를 사용하여 자동 집계에 섞이지 않도록 한다. 수동 전용 자동 분석은 아직 추가하지 않았다.

##### 5. UE에서 확인해야 할 인수 테스트
- 새 맵 생성, 원본 맵/BP 보존, 1인 client PIE 스폰 및 수동 입력 확인.
- 6→9로 두 상태 파일 및 CSV 생성, `local_script.csv`에 자동 ScriptStart/StepEnter가 없는지 확인.
- 6→7→9에서 합성 마커 및 가능한 native 교정 확인. 6→8→9에서 BurstStart/End 및 복원 확인.
- 연속 손실 중 9, PIE 종료 후 재시작, 잘못된 맵/Standalone에서 명령 실행 거부 확인.
- 원래 자동 레벨의 `lrb.Run N0 In 1` 정상 동작 재검증.

빌드/PIE/화면 검증은 이 배포 제작 환경에서 수행할 수 없었다. 구현은 C++ 및 레벨 생성 스크립트 형태이며 실제 결과는 위 인수 테스트에서 확인한다. 후속 연구 방향은 05_MoverMitigationPlan.md (당시 문서: `05_MoverMitigationPlan.md`; 현행 ZIP에 없음)를 참조한다.

오프라인 검증: 기존 CSV/자동 실행 모의 테스트 10개와 신규 에디터 생성 모의 테스트 4개. 원본 자동화 테스트와 03 문서에 남아 있던 `Scripts/RunLocalRubberband.py` 참조를 실제 `Scripts/LocalRubberband/RunLocalRubberband.py`로 정정했다(자동 실행 로직은 미변경). 재실행: `python -m unittest discover -s Scripts/Analysis -p 'test_local_rubberband_*.py'`. 모의 테스트는 C++ 컴파일이나 에디터 실동작을 대체하지 않는다.

### 단계 05 · `05_MoverMitigationPlan.md`

> 원본: `docs/Research/B_OwnerRecovery/05_MoverMitigationPlan.md`

#### 5단계 연구 계획 — Mover Plugin을 참고한 로컬 러버밴딩 완화

##### 연구 질문
서버 권위를 유지하면서 자신이 조종하는 캐릭터의 큰 위치 보정이 유발하는 역방향 이동, 화면 튐, 입력감 저하를 줄일 수 있는가? 기존 CMC 자동 기준선 및 수동 관찰 레벨을 보존하고 Mover의 설계와 구현을 조사한다. Mover가 러버밴딩을 완전히 해결한다는 전제는 두지 않는다.

##### Mover 참고 범위 (UE 5.8)
Epic의 공식 문서에서 Mover는 롤백 네트워킹을 지원하는 모듈형 이동 시스템이며 실험적 플러그인이다. Network Prediction 또는 Chaos Networked Physics 백엔드를 사용할 수 있다. 첫 비교는 Network Prediction 백엔드로 한정하고 Chaos는 별도 후속 과제로 둔다.

1. 같은 시뮬레이션 프레임의 예측 상태와 권위 상태를 비교하고 재조정/롤백/재시뮬레이션하는 경로를 조사한다.
2. `EMoverSmoothingMode::VisualComponentOffset`는 이동 루트 자체가 아니라 시각 컴포넌트를 오프셋하는 방식이다. 고정 틱과 렌더 주기 차이에 대한 보간과 큰 재조정 직후의 보정 완화는 구분한다.
3. `IFixedSmoothingService`의 공개 API는 reconcile 이후 보정 스무딩을 향후 개선 대상으로 언급한다. 이것은 해당 서비스 문서의 설명이며 Mover 전체/Chaos 백엔드가 큰 보정을 처리하지 못한다는 결론은 아니다. 설치한 UE 버전의 소스와 직접 실행으로 확인한다.

##### 조사 체크리스트
| 확인할 코드/기능 | 확인할 사항 |
|---|---|
| `UMoverComponent`, `EMoverSmoothingMode` | 시각 컴포넌트 등록, 스무딩된 상태 적용, Root/Visual 차이 |
| `FMoverDataStructBase::ShouldReconcile` 및 실제 SyncState 구현 | 위치·속도·이동 모드 불일치 조건, 비교하는 시뮬레이션 프레임 |
| Mover Network Prediction backend/liaison | 권위 상태 수신, rollback, resimulation, 최종 결과 적용 |
| `IFixedSmoothingService`, `NetworkPredictionService_Smooth.inl` | 고정 틱 스무딩 및 reconcile 전후의 표시 위치 연속성 |
| Mover Examples / `L_CharacterMovementBasics`, `AnimatedMannyPawn` | 실제 이동 입력·시각 상태·네트워크 PIE 구성 |

파일/함수명은 공개 API 및 탐색 출발점이다. 설치된 엔진의 `Engine/Plugins/Experimental/Mover/` README와 소스에서 정확한 위치·이벤트·호출 순서를 확인한 뒤 커스텀 지점을 정한다. 서버 보정 이벤트 전후 Root, Visual, Camera 및 시뮬레이션 Frame을 기록한다. CMC의 replay ID와 Mover frame ID를 같은 개념으로 강제하지 않는다.

Mover 비교는 별도의 브랜치 또는 복제 프로젝트와 신규 맵에서 시작한다. Plugins에서 Mover 및 Mover Examples 활성화, Network Prediction의 Preferred Ticking Policy=Fixed, Simulated Proxy Network LOD=Interpolated, Enable Fixed Tick Smoothing=True를 샘플 문서에 따라 확인한다. 설정은 실제 기록에 명시하고 CMC 기준선을 변경하지 않는다. 기존 ACharacter/CMC를 Mover Pawn으로 바로 바꿀 수 있다고 가정하지 않는다. 이번 배포에서는 `.uproject` 및 Config를 수정하거나 플러그인을 활성화하지 않았다.

##### 가설 및 실험군
| 그룹 | 방식 | 목적 |
|---|---|---|
| C0 | 기존 CMC | 자동 기준선 및 수동 체감 |
| C1 | CMC + 고정 시간 시각 오프셋 감소 | 보편적 비교군 |
| C2 | CMC + 입력 방향/속도 기반 시각 보정 | 자체 가설 검증 |
| M0 | Mover 기본 설정 | 기본 시스템 비교 |
| M1 | Mover + 방향/속도 기반 시각 보정 | Mover 내부 추가 효과 검증 |

H1: 고정 시간 보간은 즉시 보정보다 프레임간 튐을 줄이지만 Visual–Root 괴리가 늘 수 있다.

H2: 이동 방향 및 오차 크기를 고려해 화면상 가속/감속을 조절하면 일반적인 보간보다 입력 반대 방향 이동을 줄일 수 있다. 단, 정지, 벽 충돌, 큰 오차에서 모든 역방향 이동 제거를 보장하지 않는다.

H3: Mover의 롤백/시각 스무딩 구조에서 큰 재조정 이후의 시각적 오프셋을 별도로 다루면 기본 Mover 대비 개선될 수 있다. Mover가 이미 동일 기능을 제공하는지 확인하고 중복 스무딩을 피한다.

###### 제안 알고리즘과 서버 권위
초기 사용자 제안은 (1) 서버가 최대 허용 속도로 클라이언트 위치에 접근, (2) 클라이언트가 서버 방향으로 움직일 때 가속, (3) 반대 방향일 때 감속하는 양방향 수렴이었다. 그러나 최대 속도 제한만으로 이동의 정당성은 보장되지 않는다. 첫 구현은 **서버 추격을 하지 않고**, 정상 재조정 결과 Root/Capsule과 이전 표시 위치 사이의 오프셋만 줄이는 방향으로 한다. 실제 충돌 위치·공격/피격·입력 전송·서버 이동 계산은 변경하지 않는다. 서버 추격 정책은 검증된 입력과 경로, 이미 처리한 입력의 중복 방지 등 별도 보안 검증이 가능한 경우에만 독립 실험으로 고려한다.

시각적 오프셋 E = P_visual - P_root. 보정 시 기존 표시 위치를 가능한 한 유지한 뒤 오프셋 감소 속도를 조절한다. 정상 이동이 +X이고 표시 위치가 Root보다 앞서 있을 때는 표시 이동 속도를 감소시켜 Root가 따라오도록 한다. 이동이 서버 방향이면 가속을 고려하되, 가속도/오프셋 크기/보정 시간 상한을 적용한다. 수직 이동과 정지, 벽, 점프, 넉백, 순간이동은 별도 정책. 이동 방향과 오프셋 내적은 후보이며 최적의 함수와 파라미터는 아직 확정하지 않는다. 목표 수렴이 불가능하거나 괴리가 안전 상한을 넘으면 빠른 보정 또는 즉시 보정으로 전환한다. 카메라 위치만 별도로 스무딩할 경우 회전 입력 반응성과 충돌 처리를 별도로 검증한다.

##### 실험 순서와 측정
1. 수동 레벨 (당시 문서: `04_ManualLab.md`; 현행 ZIP에 없음)에서 큰 오차의 실제 튐과 조작감 확인, 로그/영상 확보.
2. 동일 시작 위치·이동 패턴·네트워크 조건의 CMC 기준선 자동 반복. 기존 7조건 및 B500/B1000/B2000 스트레스 조건을 분리. 합성 주입은 별도 집계한다.
3. Mover 샘플에서 Network Prediction 기본 보정 경로 계측, 동일 조건에 가까운 신규 Mover 맵 구성. 이동속도/가속도/충돌 형상/카메라/FPS/Tick 조건을 맞추고 맞출 수 없는 차이는 보고한다.
4. C1/C2, M1을 독립 구현해 비교한다. 순차적으로 기능을 추가하고 동일한 권위 보정 이벤트/입력 재생 비교로 알고리즘의 효과를 분리한다.
5. 평지 직진/정지/반전에서 시작하고 점프, 벽, 반복 교정, 전투는 이후 검증한다. 실제 시뮬레이션 오차의 크기는 replay/rollback 이후 현재 상태 변화로 별도 측정한다.

| 평가 지표 | 의미 |
|---|---|
| 역방향 이동 거리 및 시간 | 입력 방향에 반하는 실제 Visual 이동 성분 (입력 방향과 유효한 프레임 계측 추가 필요) |
| 최대 프레임간 Visual/Camera 이동, acceleration/jerk | 체감 튐. 정상 이동·시점 변화와 구분 |
| 보정 수렴 시간 | 오프셋이 정한 허용 오차 이내로 유지될 때까지 |
| 최대 및 누적 Visual–Root Gap | 표시와 로컬 판정 위치의 괴리 |
| 정상 속도 대비 편차 및 지속 시간 | 속도 변화로 인한 조작감 저하 |
| 권위 상태/충돌/공격 판정 | 완화 과정에서 서버 판정 일관성이 변경되지 않았는지 검증 |
| 사용자 평가 | 무작위 순서, 방식 이름을 숨긴 비교로 체감 불편함·조작감 조사 |

현 Recorder의 샘플은 실제 렌더 프레임과 동일하지 않다. 입력 방향과 정확한 보정 수렴 측정, 보정 완료까지의 가변 분석 구간은 후속 계측으로 추가한다. 수치 기준(오차 상한, 속도 보정률, 시간 제한)은 기준선 로그/플레이 평가를 기반으로 사전 확정한다. 연구 가설은 검증 전이며 개선을 보장하지 않는다.

##### 공식 참고 자료
- [Mover in Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/mover-in-unreal-engine?application_version=5.8)
- [무버 샘플](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/mover-examples-in-unreal-engine?application_version=5.8)
- [UMoverComponent](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8)
- [EMoverSmoothingMode](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/EMoverSmoothingMode?application_version=5.8)
- [IFixedSmoothingService](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/NetworkPrediction/IFixedSmoothingService?application_version=5.8)
- [FMoverDataStructBase::ShouldReconcile](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FMoverDataStructBase/ShouldReconcile?application_version=5.8)

검증 범위: UE 5.8 공개 문서 및 제공된 프로젝트 소스 확인. 실제 엔진 내부 코드 전체, Mover 설정 적용, PIE, 정량 결과, 보안/판정 검증은 미수행이다.

### 단계 06 · `06_QuickMitigationAB.md`

> 원본: `docs/Research/B_OwnerRecovery/06_QuickMitigationAB.md`

#### 수동 러버밴딩 완화 A/B 데모

##### 실행

이 패치는 Manual Mover Patch v2 위에 덮어쓰는 증분 패치다. 기존 `Lv_LocalRubberbandManual`을 그대로 사용하고, 맵을 다시 생성할 필요가 없다. PIE를 종료하고 에디터를 닫은 뒤 C++ Development Editor로 재빌드한다. 기존 설정(Play As Client, 1 player, Run Under One Process)을 유지한다. 별도의 콘솔 명령, 기록 시작, 네트워크 에뮬레이션 설정은 필요 없다.

- 기본 시작 상태: `BASELINE OFF`, `Auto test ON`.
- WASD로 장애물이 없는 평지에서 계속 이동한다. 서버와 클라이언트가 지상에서 150 cm/s 이상 움직일 때, 동일 프로세스에 있는 서버 캐릭터의 위치를 이동 방향 반대로 150 cm까지 swept 이동시키는 시험용 결함을 약 4초 간격으로 발생시킨다. 서버 CMC의 실제 보정 콜백이 발생하는지 HUD에서 확인한다. 이는 네트워크 장애 자체의 재현이 아니며 보정이 항상 발생한다는 보장은 없다.
- `M`: 기본/완화 모드 전환. 보정이 진행 중일 때 OFF로 바꾸면 남은 시각적 오프셋이 즉시 제거되므로, 비교는 보정 사이에 전환해서 다음 보정부터 관찰한다.
- `R`: 자동 시험 결함 ON/OFF. OFF에서도 자연 발생하는 CMC 보정에 대한 완화 기능은 독립적으로 동작한다.
- HUD: `Test shifts`(실제로 이동한 서버 시험 결함 횟수), `CMC corrections`(네이티브 보정 콜백 누적 횟수), `Last replay shift`(보정 전부터 재실행 직후까지의 루트 위치 변화; 재실행이 없는 경우 틱 종료까지의 변화), `Visual offset`(현재 남은 수평 시각 오프셋).
- 기존 6번/콘솔 ManualStart를 사용하면 데모의 자동 결함 및 완화 모드를 끄고 이전 기준선 기록 절차를 사용한다. 기록 중 M/R은 무시된다. 기록 종료 후 R로 자동 시험을 다시 켤 수 있다.

##### 완화 구현

Mover의 실제 도입이 아니라 CMC에서 판정과 표현을 분리하는 첫 시제품이다. 기존 `OnClientCorrectionReceived` 콜백에서 보정 전 루트 위치를 저장하고 `ClientUpdatePositionAfterServerUpdate` 호출 직후 루트 위치와의 차이를 계산한다. 기존 위치 보정, Saved Moves 재실행, 서버 권위, 실제 이동 속도는 변경하지 않는다. 수평 오프셋을 최대 200cm까지 Mesh와 SpringArm의 TargetOffset에 적용하고 0.45초 동안 선형으로 감소시킨다. 카메라 회전 입력은 변경하지 않는다. 연속 보정 시 남은 오프셋과 합산 후 제한한다. 공중 이동, 30cm를 넘는 수직 보정, 캡슐 swept query로 장애물이 감지되는 상황에서는 완화를 취소한다. 이 예외 정책은 안전을 위한 초기 설정이며 완전한 충돌/카메라 검증은 아니다.

실험용 서버 위치 변경은 PIE 전용 테스트 결함이며 완화 알고리즘의 일부가 아니다. 서버가 클라이언트 위치를 신뢰하거나 추격하도록 하는 코드가 아니다. 별도의 RPC는 추가하지 않았다. 기존 자동 실험 맵 및 게임 빌드에선 이 데모 기능을 사용하지 않는다.

##### 검증

기존 Python 테스트 14개 통과. 신규 패치의 C++ 빌드, PIE 실행, BP와 컴포넌트 틱 순서, 시각적 스무딩 및 보정 유도 성공 여부는 UE 5.8 환경이 없어 미검증. HUD의 `Test shifts` 증가에도 `CMC corrections`가 증가하지 않는 경우에는 실제 러버밴딩 재현이 성공한 것이 아니다. 이 경우 로그 및 HUD를 확인한다. 장기적 연구는 05_MoverMitigationPlan.md를 참조한다.

### 단계 07 · `07_MoverComparison.md`

> 원본: `docs/Research/B_OwnerRecovery/07_MoverComparison.md`

#### 실제 Mover 비교 레벨 (UE 5.8)

##### 목적

`Lv_LocalRubberbandCompare` 한 레벨에서 **1 = 기본 CMC, 2 = 기존 자체 완화 CMC, 3 = 실제 Mover + Network Prediction** 을 직접 조작하며 비교한다. Mover를 흉내 내는 알고리즘을 추가하는 것이 아니라 Epic의 Mover Examples `AnimatedMannyPawn` Blueprint를 로드해 서버에서 생성/빙의한다. 기존 CMC 맵, 6~9 수동 기록과 자동 실험은 그대로 둔다. 이 패치는 `AIReplication_QuickMitigation_AB_Patch.zip`까지 적용한 상태가 전제다.

##### 최초 한 번 설정

1. PIE 종료 후 에디터를 닫고 패치를 프로젝트 루트에 덮어쓴다. `GE_AIReplication.uproject`를 덮어쓰지 않는다.
2. 일반 Python이 설치되어 있다면 프로젝트 루트 PowerShell에서 `py Scripts/LocalRubberband/EnableMoverComparison.py` 실행. 기존 .uproject의 다른 설정을 유지하며 Mover, MoverExamples, NetworkPrediction을 활성화하고 최초 백업을 만든다. 또는 에디터 Edit → Plugins에서 Mover, Mover Examples를 켜고 재시작한다 (Network Prediction 의존성도 활성화 확인).
3. Development Editor x64 빌드 후 에디터를 시작한다. Project Settings → Network Prediction에서 Epic의 샘플 권장 설정을 적용한다: Preferred Ticking Policy = Fixed, Simulated Proxy Network LOD = Interpolated, Enable Fixed Tick Smoothing = true. 카오스 물리 백엔드는 사용하지 않으므로 Async Physics는 따로 켜지 않는다. 설정은 프로젝트 전체의 Network Prediction에 영향을 주므로 기존 값이 중요하면 기록한다.
4. Save All → File → Execute Python Script → `Scripts/LocalRubberband/SetupMoverComparison.py`. `/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandCompare`가 생성된다. 이미 있으면 덮어쓰지 않고 열기만 한다. 에디터에서 생성 실패 시 기존 `Lv_LocalRubberbandManual`을 Save Current Level As로 위 이름에 복제하고 World Settings → GameMode Override = `BP_LocalRubberbandGameMode`를 확인한다.
5. 기존 PIE 설정 유지: Number of Players 1, Net Mode Play As Client, Run Under One Process ON, Enable Network Emulation OFF. 새 비교 맵에서 Play.

##### 조작

- WASD, 마우스, Space: 기존 이동 및 샘플 Pawn의 조작.
- `1`: CMC 기본 보정. `2`: CMC 자체 시각 스무딩 (수평 최대 200 cm, 0.45초). 같은 CMC Pawn에서 바로 변경한다.
- `3`: 실제 Mover `AnimatedMannyPawn` (Network Prediction). CMC와 다른 Pawn을 서버가 PlayerStart 근처에서 생성 및 Possess하므로 잠깐의 전환과 위치 초기화가 있다. 1/2로 돌아갈 때도 마찬가지다. 전환 순간의 이동은 러버밴딩으로 세지 않는다.
- `R`: 자동 네트워크 장애 ON/OFF. 기본 ON. 별도 기록이나 콘솔 명령 필요 없음.
- 5초 정상 구간이 지난 뒤 WASD 이동 입력이 있는 경우, 클라이언트 NetDriver 양방향 100% 패킷 손실을 1.2초 적용하고 원래 설정 복원. 각 모드에 동일한 조건 사용. 모드 변경/PIE 종료/비활성화 시 복원. 모드 전환 후 5초 대기. 네트워크 에뮬레이션을 PIE에서 별도로 켜지 않는 것을 권장한다.
- 이전 수동 맵의 150cm 서버 위치 강제 이동은 새 맵에서는 사용하지 않는다. Mover의 동기화 상태를 무시하고 서버 Actor 위치를 덮어쓰면 공정하지 않기 때문이다.

##### 화면 표시 및 해석

`1 CMC BASELINE` / `2 CMC MITIGATION` / `3 MOVER / NETWORK PREDICTION`이 실제 현재 Pawn 기준으로 표시된다. MoverComponent와 Network Prediction Liaison이 존재하지 않으면 `BACKEND NOT VERIFIED`로 표시하고 자동 장애를 중지한다. `NETWORK LOSS 100% BOTH` 동안 직진 또는 방향 전환하고, `NETWORK RESTORED TO PIE SETTINGS` 직후의 움직임을 비교한다. `Bursts`는 장애 주입 횟수이지 러버밴딩 횟수가 아니다. CMC에서만 `CMC callbacks (pawn total)`, `Last shift`, `Offset`을 표시한다. Mover rollback 수는 아직 계측하지 않는다. 패킷 손실이 항상 위치 보정을 발생시키는 것은 아니다. Mover가 부드럽다는 결론을 내리기 전에 같은 움직임을 반복하고 실제 보정 여부를 별도 검증해야 한다.

##### 문제 해결

- Mover 전환 실패: Content Browser의 Settings → Show Plugin Content/Show Engine Content 활성화 후 `/MoverExamples/Pawns/AnimatedMannyPawn` 확인. 플러그인 설치 경로/버전에서 샘플 이름이 달라지면 스크립트의 MOVER 및 C++ `MoverClassPath`를 일치시킨다. 에디터에서 공식 `L_CharacterMovementBasics`의 기본 Pawn이 정상 조작되는지도 먼저 확인 가능하다.
- Mover는 샘플 Pawn의 입력 매핑 초기화를 그대로 사용한다. 전환 시 CMC 컨텍스트를 제거하고 CMC 복귀 시 캡처한 컨텍스트를 복원한다. Mover에서 키 입력이 작동하지 않으면 `No active input contexts` 표시 및 샘플 Blueprint의 Input Mapping Contexts Applied / PawnClientRestart / Enhanced Input 초기화 확인. 공식 샘플 자체는 동작하지만 비교 레벨에서 입력이 동작하지 않는 경우, 샘플의 PlayerController 의존성을 확인할 필요가 있다. 현재 설치 환경에서 검증하지 못한 항목이다.
- `BACKEND NOT VERIFIED`: MoverComponent의 Backend Class가 `MoverNetworkPredictionLiaisonComponent`인지, Pawn 복제가 활성화되어 있는지 확인. Chaos/Standalone 샘플로 대체하지 않는다.
- CMC 모드에서 러버밴딩이 발생하지 않으면 방향 전환/급정지를 섞어 반복한다. 기존 `Lv_LocalRubberbandManual`에서 강제 보정 데모는 계속 사용 가능하다.
- 원래 네트워크 설정 복원은 NetDriver가 유효한 동안 수행된다. 종료 시 Driver 자체가 파괴되면 다음 PIE는 새 Driver를 사용한다.

##### 범위/보안

플레이어 입력 및 위치 판정은 원래 서버 권위를 유지한다. 새 비교 도구는 WITH_EDITOR && DO_ENABLE_NET_TEST와 PIE 레벨 이름/NetMode로 제한한다. 별도의 이동 RPC나 서버의 클라이언트 위치 추격을 추가하지 않는다. 같은 프로세스 안의 Dedicated Server에서 PlayerId에 일치하는 Controller만 서버가 정한 PlayerStart로 교체한다. 샘플 Pawn과 CMC의 속도, 카메라, 애니메이션, 물리 설정이 완전히 동일하지 않으므로 현재는 체감 데모이며 엄밀한 알고리즘 평가 실험은 아니다.

##### 공식 참고

- https://dev.epicgames.com/documentation/ko-kr/unreal-engine/mover-examples-in-unreal-engine (AnimatedMannyPawn 및 Fixed/Interpolated/Smoothing 설정)
- https://dev.epicgames.com/documentation/en-us/unreal-engine/comparing-mover-and-character-movement-component-in-unreal-engine
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverNetworkPredictionLiaisonCo-
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/EnhancedInput/UEnhancedPlayerInput/GetAppliedInputContextData

##### 검증 범위

이 패치는 소스/설정/레벨 생성 스크립트를 제공한다. UE 5.8 설치가 없는 환경에서 C++ 빌드, 실제 `.umap` 생성, Pawn possession, 샘플 입력 매핑 및 시각적 개선은 검증하지 못했다. Mover의 기본 스무딩을 사용하며 새 Mover 완화 알고리즘이나 rollback 계측을 구현한 것은 아니다.

### 단계 08 · `08_MoverTelemetry.md`

> 원본: `docs/Research/B_OwnerRecovery/08_MoverTelemetry.md`

#### CMC / Mover 실시간 관찰 및 소스 분석 (UE 5.8)

##### 목적

`Lv_LocalRubberbandCompare`에서 1(기본 CMC), 2(기존 0.45초 시각 보정), 3(실제 Mover + Network Prediction)을 그대로 사용한다. 이번 변경은 **관찰 도구**이며 이동, 네트워크 장애, 보정 정책 자체를 변경하지 않는다. 서버 위치를 추격시키거나 클라이언트 위치를 신뢰하지 않는다.

##### 적용

1. 기존 ABC v2 및 Setup Fix 적용 상태에서 PIE와 에디터를 종료한다.
2. 이 패치를 프로젝트 루트에 덮어쓴다. `GE_AIReplication.uproject`는 변경하지 않는다. 기존 `Mover`, `MoverExamples`, `NetworkPrediction` 플러그인 활성화 상태를 유지한다. `GE_AIReplication.Build.cs`에 Mover 모듈 의존성이 추가되므로 직접 변경한 Build.cs가 있다면 `PublicDependencyModuleNames`의 `"Mover"`만 병합한다.
3. Development Editor x64로 빌드하고 에디터를 재실행한다. 기존 비교 레벨을 열고 Play As Client / Number of Players 1 / Run Under One Process ON / 별도 Network Emulation OFF로 실행한다. 레벨 재생성은 필요 없다.
4. 1/2/3 모드 선택, WASD 이동. R로 자동 손실 ON/OFF, V로 위치 마커 표시 ON/OFF (기본 ON). 기록은 자동 시작하며 PIE 종료 시 마지막 버퍼를 저장한다.

##### HUD / 마커

- 초록: 동일 프로세스 내 실제 Dedicated Server의 현재 이동 루트 위치. PlayerId와 Pawn 클래스가 일치할 때만 표시. 서버 데이터는 네트워크로 전송받은 스냅샷이 아니라 읽기 전용 관찰이다.
- 노랑: 클라이언트 이동 루트. CMC는 캐릭터 루트, Mover는 GetUpdatedComponent 결과.
- 청록: 시각적 기준점(이동 루트 + 기본 Mesh/Visual 배치 오프셋을 제거한 현재 표시 오프셋). Mesh 원점 그 자체가 아니다. 정상적인 수직 Mesh 배치가 큰 보정으로 잘못 집계되지 않도록 처리한다. 구성/애니메이션에 따른 오프셋도 포함될 수 있다.
- reported: CMC Velocity 또는 Mover GetVelocity의 수평 크기. root/visual/camera: 연속 world post-actor-tick 위치 샘플의 XY 이동 거리 / 실제 경과 초. 렌더링 픽셀 속도가 아니며 카메라 회전/lag도 포함할 수 있다. 카메라는 PlayerCameraManager의 조회 시점 캐시이다.
- Visual offset: 시각 컴포넌트의 세계 위치와 루트의 기본 시각 배치 위치 차이의 3D 크기. 모든 값 cm 또는 cm/s.
- Server-now gap: 서버 현재 위치와 클라이언트 현재 위치 차이. 두 시뮬레이션 프레임은 일치하지 않을 수 있으므로 **Prediction Error가 아니다**. 단순 지연 자체도 포함된다.
- CMC callbacks: 현재 관찰 구간의 OnClientCorrectionReceived 호출 수. 이전 HUD에는 Pawn 누적값도 남아 있다. Last shift는 입력 재실행 후 마지막 완료된 위치 이동(콜백 순간의 서버 위치 차이 아님); 새 콜백과 같은 프레임에 아직 갱신되지 않을 수 있다.
- Mover rollbacks: 실제 OnPostSimulationRollback 호출 수. 바인딩 이후 현재 구간에서 집계하고, 마지막 무효화된 프레임 → 복원 프레임을 표시한다. Bursts는 네트워크 장애 주입 횟수이며 rollback이나 correction 수가 아니다. 서로 다른 이벤트를 횟수만으로 동일하게 비교하지 않는다.
- NA: 해당 모드에 맞지 않거나 값을 읽지 못했거나 샘플 간격이 유효하지 않은 값. 0은 관찰값이다. 데이터 조회는 엔진의 공개 Blueprint 함수만 호출하고 반환 타입을 확인한다.

##### CSV

`Saved/Experiments/LocalRubberbandCompare/<GUID>/samples.csv` 및 `mover_rollbacks.csv`. Output Log에 실제 세션 폴더 출력. 초당 한 번 버퍼를 추가 기록하고 PIE 정상 종료 시 flush. 비정상 종료 시 끝부분이 유실될 수 있다. 기존 자동/수동 실험 폴더는 변경하지 않는다.

samples.csv는 경과 시간(단조 시계), segment, mode, 장애 상태/횟수, 샘플 간격, root/visual/camera/server의 XYZ 위치, 보고 속도와 각 샘플 수평 속도, 시각 오프셋, 현재 서버 위치 괴리, CMC 콜백/마지막 replay shift, Mover rollback 누적 수를 기록한다. 모드 변경이나 Pawn 변경 시 새 segment를 시작하고 첫 위치 차분을 NA로 처리한다. 250ms 이상의 샘플 간격도 차분에서 제외한다. 동일 프레임의 예측 오차, 정확한 보정 수렴 시간, 리샘플된 jerk는 이번에 구현하지 않는다. Mover callback 기록은 관찰 시작 이후의 것만 담는다.

mover_rollbacks.csv는 실제 이벤트 발생 시간, segment, 구간 내 순번, 복원할 서버 프레임(to_server_frame), 무효화된 서버 프레임(from_server_frame)을 담는다. 프레임 차이는 무효화된 범위의 단서이지 실제 재시뮬레이션 횟수나 위치 보정 거리와 동일하지 않다.

##### 첫 비교

1. 1번 모드에서 평지 직진/급정지/방향 전환을 20~30초 반복. R은 ON. 장애 직후 콜백 증가 및 root/visual/camera 속도 변화 확인.
2. 2번으로 바꾸고 비슷한 움직임을 반복. reported 속도는 유지되는데 visual 속도가 감소하는지, Visual offset이 감소하는지 관찰.
3. 3번으로 전환하고 동일한 움직임 반복. 롤백 이벤트 발생 여부 및 화면 위치 변화 확인. 이벤트가 없다면 장애 주입만 발생한 것이므로 보정 완화가 성공했다고 결론내리지 않는다.
4. PIE 종료 후 CSV를 비교. 각 segment의 첫 샘플, Pawn 전환을 제외한다. 기본 이동 속도/카메라/애니메이션이 서로 달라 아직 엄밀한 성능 비교는 아니다.

##### Mover 코드 분석 경로 (공개 API 기반, 설치된 엔진 원본에서 추가 검증)

엔진 루트 `Engine/Plugins/Experimental/Mover/Source/Mover/`:
- `Public/MoverDataModelTypes.h` 및 해당 cpp: sync state와 ShouldReconcile 경로(실제 비교 허용치 및 필드 확인).
- `Public/Backends/MoverNetworkPredictionLiaison.h` 및 해당 cpp: Network Prediction과 Mover 연결, 상태 복원/시뮬레이션/최종화 호출 순서.
- `Public/MoverComponent.h` 및 해당 cpp: OnSimulationRollback, OnPostSimulationRollback, GetUpdatedComponent, GetPrimaryVisualComponent, GetBaseVisualComponentTransform, SmoothingMode, 스무딩된 상태의 적용 경로.
- `Public/Debug/MoverDebugComponent.h` 및 해당 cpp: 엔진 내장 이동 이력과 롤백 디버그의 동작.
- `Engine/Plugins/Runtime/NetworkPrediction/Source/NetworkPrediction/Public/Services/NetworkPredictionService_Smooth.inl`: 고정 tick 사이의 보간과 재조정 이후 큰 위치 차이의 스무딩을 분리해서 조사. 공개 IFixedSmoothingService 설명은 재조정 이후 보정 스무딩을 향후 개선으로 언급한다. 이것만으로 5.8의 모든 Mover 백엔드에 큰 위치 보정 스무딩이 없다고 결론내릴 수 없다.

공식 자료:
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UMoverDebugComponent
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FMoverTimeStep
- https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/NetworkPrediction/IFixedSmoothingService

##### 검증 및 제한

실제 UE 5.8 소스 전체/바이너리에 접근할 수 없는 환경에서 작성했다. 공개 API의 rollback delegate, FMoverTimeStep.ServerFrame, Mover getter, World post-actor-tick 이벤트를 확인했으며 실제 UHT/C++ 빌드와 PIE는 미검증. Mover가 MinimalAPI이므로 getter는 공개 Blueprint UFunction을 통한 읽기 전용 조회로 처리한다. UE 빌드에서 delegate 시그니처가 다른 경우 설치 엔진의 MoverComponent.h를 기준으로 확인해야 한다. Mover 의존성을 게임 모듈에 추가하지만 실험 동작은 WITH_EDITOR && DO_ENABLE_NET_TEST 및 PIE 비교 맵 클라이언트로 제한한다. 서버와 클라이언트가 한 프로세스에서 실행하는 전용 실험 도구이지 출시 게임의 보정 로직이 아니다. 기록 및 디버그 드로잉의 성능 영향도 향후 계측해야 한다.

### 단계 09 · `09_AutomaticObservation.md`

> 원본: `docs/Research/B_OwnerRecovery/09_AutomaticObservation.md`

> 최신 비교 Pawn 및 N-key 정상 관측은 10_MoverParity.md (당시 문서: `10_MoverParity.md`; 현행 ZIP에 없음) 참고. 기존 O-key 장애 일정은 유지합니다.

#### 자동 관측 A/B/C — UE 5.8

##### 목적과 적용

`Lv_LocalRubberbandCompare`에서 직접 키를 조작하는 대신 일정한 입력을 세 이동 모드에 반복하고, 기존 telemetry의 위치·속도·롤백/교정 정보를 자동 저장한다. 기존 1/2/3, R, V 수동 기능과 기존 자동/수동 맵은 유지한다. Mover 또는 CMC 보정 알고리즘 자체는 변경하지 않는다.

1. 이전 Mover Telemetry 패치까지 적용된 프로젝트에서 PIE 및 에디터를 종료한다.
2. 새 ZIP을 프로젝트 루트에 덮어쓴다. Build.cs, uproject, 레벨은 수정하지 않는다.
3. Development Editor x64 빌드 후 에디터를 열고 기존 `Lv_LocalRubberbandCompare`를 실행한다. Play As Client / Number of Players 1 / Run Under One Process ON / PIE Network Emulation OFF. 기존 Mover 플러그인 및 Network Prediction 설정을 유지한다.
4. 게임 화면에 포커스를 두고 WASD/마우스/패드 입력을 모두 놓은 상태에서 **O (영문 O)** 를 누른다. 1→2→3 순서로 자동 관측한다. 각 모드에서 서버가 동일 PlayerStart를 사용해 새 Pawn을 생성하며, 빙의 및 W/S 매핑을 확인한 후 최소 2초 대기한다. 새 Pawn의 충돌 때문에 실제 스폰 위치는 엔진이 조정할 수 있다. PlayerStart 주변에 양방향으로 충분한 평지가 있어야 한다. 시작 각도는 PlayerStart yaw를 사용한다.
5. 관측 중에는 조작하지 않는다. 마우스 시점 입력은 임시로 무시하며 1/2/3/R은 잠근다. 실제 키/패드 입력은 완전히 차단하지 않으므로 관측에 섞이면 안 된다. O를 다시 누르면 취소된다. PIE 종료도 취소로 기록한다. 네트워크 설정, 시점 입력, 자동 손실 토글을 복원하고 기존 수동 모드로 돌아간다. 완료/취소 시 마지막 Pawn에 머물며 원래 모드로 자동 복귀하지 않는다.

##### 고정 입력 및 장애 일정

각 모드에서 20초, 5초 주기 네 번. 0~2초 W, 2~4초 S, 4~5초 정지(키 해제)를 반복한다. 첫 5초는 정상 통신 기준 구간이다. 시험 경과 6.5, 11.5, 16.5초에서 양방향 100% 패킷 손실을 1.2초간 설정한다. 손실 도중 W→S 전환이 발생한다. 실제 설정 시점은 프레임 단위이며 단조 실시간 시계로 기록한다. 정상 구간은 PIE 원래 네트워크 설정이다. PIE 별도 에뮬레이션을 켜지 않는다. 전체는 60초의 시험 구간 + Pawn 전환 및 준비 시간이다.

공개 UPlayerInput::InputKey와 FInputKeyParams를 사용해 W/S press/release를 보내므로 실제 Enhanced Input 매핑과 Mover/CMC 이동 처리 경로를 사용하도록 설계했다. 이동 루트를 순간 이동시키거나 서버에 클라이언트 위치를 반영하지 않는다. 첫 정상 주기에서 전진/후진 방향 이동(30cm 이상)을 확인한다. 입력 미작동, Pawn 교체 실패, 매핑 대기 초과, 긴 tick/샘플 공백, 파일 쓰기 실패 등은 중단 사유로 기록한다. 자동 시험 도중 기존 R 스케줄은 중지한다. 전환/준비 구간에는 자동 샘플을 기록하지 않는다. 사용자 입력 혼입 또는 모든 충돌을 검출하는 것은 아니므로 결과를 눈으로도 확인한다.

##### 결과 파일

`Saved/Experiments/LocalRubberbandCompareAuto/<GUID>/`

- `samples.csv`: 기존 telemetry 컬럼 + `auto_trial_s`(모드별 상대 시간), `auto_input`(W/S/REST). `time_s`는 자동 실행 시작 기준 단조 시간, mode는 1/2/3, segment는 모드별 새 구간. 기존 수동 파일에는 두 신규 컬럼이 NA로 들어간다.
- `mover_rollbacks.csv`: 기존 Mover 롤백 이벤트. `time_s`는 같은 자동 실행 시간축이다. 데이터 행이 없어도 정상적으로 롤백 이벤트가 없었던 경우일 수 있다.
- `auto_events.csv`: `run_start`, `trial_prepare`, `trial_start`, `input`, `burst_start`, `burst_end`, `trial_complete`, `run_complete` 또는 `run_abort`의 실제 시각과 사유. 준비 구간의 trial_time_s는 NA. 완주 판정은 `run_complete`가 있고 1/2/3 각각 `trial_complete`가 존재해야 한다. 중단 파일은 보존하지만 완주 데이터와 합치지 않는다.

HUD에 AUTO 1/3~3/3, 시험 경과 시간, 현재 W/S/REST, 장애 상태를 표시한다. 완료 후 Output Log `[LRB Auto]`에서도 폴더 및 사유를 확인할 수 있다. CSV는 버퍼링 후 주기적으로 기록하며 완주/취소/정상 종료 시 flush한다. 비정상 종료는 마지막 데이터가 유실될 수 있다.

선택: 프로젝트 루트에서 `python Scripts/Analysis/check_mover_auto_run.py "Saved/Experiments/LocalRubberbandCompareAuto/<GUID>"`로 입력 일정, 장애 시점, 샘플 범위 및 완료 마커를 검사한다. PASS는 기록 범위 검사이지 완화 효과의 증명이 아니다.

##### 해석 및 후속 검증

동일 입력과 장애 조건은 동일 위치 궤적/동일 보정 횟수를 보장하지 않는다. CMC/Mover의 최대 속도, 가속/감속, 충돌, 카메라, 애니메이션 설정은 아직 같지 않다. 패킷 손실도 러버밴딩을 반드시 발생시키지 않는다. 각 모드의 정상 구간과 장애 구간을 비교하고 CMC callbacks, Mover rollbacks를 다른 이벤트로 유지한다. `server_now_gap_cm`은 동일 시뮬레이션 프레임의 예측 오차가 아니다. 첫 비교 이후 독립 반복과 순서 균형화, 이동 설정 일치 및 동일 프레임 계측을 추가할 예정이다. 이번 기본 시험은 고정 1→2→3 순서, 모드당 한 번이며 세 번의 손실은 독립 반복이 아니다.

##### 검증 범위

엔진 독립 C++ 일정 테스트(`Scripts/Analysis/test_local_rubberband_auto_plan.cpp`)를 실행했다. 실제 UE 5.8 UHT/C++ 빌드, 키 주입/Enhanced Input 매핑, Pawn 전환, PIE CSV 출력은 미검증이다. 실제 설치 엔진에서 먼저 1회 시험 후 `run_complete` 및 CSV를 확인해야 한다. 공식 공개 API: https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UPlayerInput/InputKey 및 https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FInputKeyParams?application_version=5.8 .

### 단계 10 · `10_MoverParity.md`

> 원본: `docs/Research/B_OwnerRecovery/10_MoverParity.md`

#### CMC / Mover 비교 조건 통일 (초기 구현)

##### 목표
이전 Trials의 500 vs 800 cm/s 및 카메라/입력 차이를 제거하기 위해, `AnimatedMannyPawn`을 직접 소환하는 대신 `ALocalRubberbandMoverPawn`을 사용한다. Mover의 Network Prediction backend 및 기본 Walking/Falling을 사용하며 CMC 서버 권위나 기존 0.45초 완화 정책은 변경하지 않는다.

##### 적용
- 최신 AutoObservation v2 적용 프로젝트의 루트에 이 패치를 덮어쓴다. 에디터 종료 후 Development Editor x64 빌드 후 재실행. Mover 및 Network Prediction 플러그인은 활성 상태를 유지한다. Mover Examples는 더 이상 이 비교 Pawn에 필요한 에셋이 아니지만 기존 프로젝트 설정은 변경하지 않는다.
- 기존 `Lv_LocalRubberbandCompare` 사용. 레벨 재생성 불필요. Play As Client / 1 player / Run Under One Process / Network Emulation OFF.
- R로 수동 자동 장애를 끄고 1, 2, 3에서 직접 조작을 비교한다. 3은 native Pawn으로 교체. 시작 위치에서 다시 생성된다.
- **N**: 세 모드 각 20초, 장애 없이 W 2초 / S 2초 / 정지 1초를 4회 반복. 클라이언트/서버 NetDriver packet simulation을 기본값으로 설정하고 종료 시 원래 설정을 복구한다. PIE 네트워크 에뮬레이션은 OFF로 유지할 것. N 또는 O 재입력으로 취소.
- **O**: 기존 장애 시험 (각 20초, 1.2초 양방향 손실 3회). N 결과를 먼저 검증한다.
- V: 위치 마커 표시. 기존 CSV 및 롤백 계측 유지.

##### 맞춘 항목과 남은 차이
기준은 실제 `BP_LocalRubberbandCharacter_Clean`의 CDO(클래스 기본값)이다. 기존 Blueprint를 수정하지 않는다. Mover는 같은 Capsule 크기/프로필, Mesh 및 material, Mesh 상대 transform, SpringArm 길이/오프셋/회전/lag/충돌, Camera FOV/transform, Enhanced Input 액션을 읽는다. 같은 CMC context를 복원하고 동일한 yaw 기반 월드 방향 변환을 사용한다. 자동 실험의 카메라 yaw는 PlayerStart yaw로 고정한다. W/S 키 주입과 입력 일정은 그대로 유지한다. 실제 이동은 Mover가 수행하며 위치를 강제로 변경하지 않는다.

공통 설정은 MaxSpeed=MaxWalkSpeed(기존 관측 500), Acceleration=MaxAcceleration, Deceleration=BrakingDecelerationWalking, GroundFriction, BrakingFriction, BrakingFrictionFactor, separate braking flag, TurningRate=RotationRate.Yaw, JumpUpwardsSpeed=JumpZVelocity, MaxStepHeight, MaxWalkSlopeCosine이다. 런타임 CDO와 실측이 다르면 확인 필요. `[LRB Parity]` 로그에 설정과 준비 여부를 남긴다. Mover의 SmoothingMode는 VisualComponentOffset으로 지정하고 PrimaryVisualComponent는 Mesh로 지정한다. 이는 큰 보정 스무딩 보장과는 다르다.

ABP_PlayerCombat 에셋 문자열과 설명에서 ACharacter/CharacterMovementComponent 캐스팅이 확인되므로 Mover에 동일 ABP를 그대로 붙이지 않는다. 동일 프로젝트 `BS_Idle_Walk_Run`을 단일 노드 재생하고 시뮬레이션 속도 및 방향으로 구동한다. 기존 CMC ABP의 IK, 점프/착지, Root Motion, combat 및 state machine은 재현하지 않는다. 평지 걷기/달리기 비교가 우선이며 CMC와 Mover의 내부 회전, 마찰, air control, 카메라 tick 순서, 실제 애니메이션 및 물리 이동은 여전히 다를 수 있다.

##### 결과
N 결과는 `Saved/Experiments/LocalRubberbandCompareClean/<GUID>/`. O 결과는 기존 `LocalRubberbandCompareAuto` 경로. `samples.csv`에 시작 yaw, root yaw, camera yaw/pitch가 추가된다. 기존 `auto_events.csv`, `mover_rollbacks.csv` 유지. 새 N 결과에 아래 분석을 실행할 수 있다.

```
python Scripts/Analysis/check_mover_auto_run.py "<GUID folder>"
python Scripts/Analysis/analyze_mover_clean.py "<GUID folder>"
```

정상 전진 속도(steady 구간 median), 90% 속도 도달 시간, 반전 시간(월드 투영 signed position velocity), 정지 시간(5 cm/s 이하), 정지 구간 순변위, 횡방향 편차, 카메라와 루트의 거리 비교를 출력한다. 반복 4개는 동일 trial 내 cycle이지 독립 run이 아니다. 임시 연구 목표: 정상 속도 5% 이내, 정지/반전 시간 차이 0.1초 이내, 고정 시점 카메라 거리 차이 5 cm 이내를 검토(합격 기준 확정 아님). 육안 및 실제 곡선을 함께 검토하고 파라미터를 조정한 뒤 O 재측정.

##### 검증 상태
공개 UE 5.8 API와 기존 소스/에셋을 확인했고, 오프라인 일정/CSV 분석 테스트만 수행했다. UE 빌드, 네이티브 Pawn 생성, Mover 초기화, 애니메이션, 입력, 서버/클라이언트 설정 동일성, N 실측은 미검증. `MinimalAPI` 내보내기 문제나 새 Pawn의 설정 준비 오류가 있으면 Output Log를 확인해야 한다. 레벨 및 기존 자동 실험 코드/에셋의 구조는 유지한다.

공식 API 참고: https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UCharacterMoverComponent?application_version=5.8 ; https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/UCommonLegacyMovementSettings?application_version=5.8 ; https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/Mover/FCharacterDefaultInputs?application_version=5.8

### 단계 11 · `11_MoverCauseResearch.md`

> 원본: `docs/Research/B_OwnerRecovery/11_MoverCauseResearch.md`

#### Mover 본인 러버밴딩 원인 규명 — 1차 탐색 실험

##### 목적
새 보정 알고리즘을 적용하지 않는다. 기존 Parity Pawn의 Mover/Network Prediction과 카메라, 기본 스무딩 설정을 유지한다. B의 원격 캐릭터 실험과 달리 Autonomous Proxy를 대상으로 지연/지터/손실 및 송수신 방향별 보정 발생을 비교한다. 이 단계에서 인과관계나 체감 개선율을 확정하지 않는다.

##### 설치 및 실행
기존 AIReplication_Mover_Parity_Patch 적용 프로젝트에 이 ZIP을 덮어쓴다. UE 5.8 Development Editor 빌드. 기존 Lv_LocalRubberbandCompare에서 PIE Play As Client, Number of Players 1, Run Under One Process ON, PIE Network Emulation OFF. 빈 평지와 기존 PlayerStart를 사용한다. 처음 실행은 기존 CMC가 소유된 상태에서 입력 매핑이 준비된 뒤 K를 누른다. 수동 이동/시점 입력 금지. K/N/O 재입력으로 취소 가능. N/O는 기존 ABC 실험 그대로다. 연구 중 디버그 구체는 숨긴다. 각 시험 새 Mover Pawn, 매핑 준비 후 2초 대기, 20초 입력. 각 trial의 처음 5초 정상, 이후 15초 조건 적용. W 2초, S 2초, release 1초 반복. BURST_BOTH의 경우 6.5/11.5/16.5초에 1.2초 양방향 손실 100%. 종료/취소 시 네트워크 설정과 look 입력 복원. 완료 메시지 및 폴더 확인. 첫 trial의 N0에서 W/S 동작 확인.

##### 조건 (클라이언트 NetDriver 기준; ms는 편도 주입 설정, 실제 RTT 아님)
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

##### 결과
Saved/Experiments/LocalRubberbandMoverResearch/<GUID>/
- samples.csv: 기존 계측 + research_trial, condition, profile_applied, client_last_sim_frame, server_last_sim_frame, reported_vx/vy/vz, sim_intent_x/y/z(조회 불가 시 NA)
- mover_rollbacks.csv: 기존 콜백 프레임 + research_trial, callback_root_xyz(콜백 시점 Actor 위치, 보정 전후 차이 아님)
- auto_events.csv: 입력 및 조건 적용, 시험 완료/취소

`python Scripts/Analysis/analyze_mover_research.py "Saved/Experiments/LocalRubberbandMoverResearch/<GUID>"`

완료/입력/조건/샘플/롤백 기록 일관성 검사 후 research_trial_metrics.csv 및 (콜백이 관측된 경우) research_rollback_intervals.csv 생성. N0를 기준으로 조건별 3회 중앙값을 비교한다. 초과 속도는 750cm/s 기준의 **시간 비율**, 최대 프레임 이동량과 별개로 기록한다. 입력 반대 이동은 정상 관성까지 포함하는 raw 값이므로 N0 및 입력 전환 시점과 비교한다. Rollback interval은 같은 두 화면 샘플 사이의 콜백들을 묶어 본다. root/visual/camera 이동 벡터 및 입력 방향 투영을 기록하나 일반 이동과 보정이 합쳐진 관측값이며, 실제 reconcile delta가 아니다.

##### 연구상 중요한 한계와 후속 실험
- 서버 현재 위치 vs 클라이언트 현재 위치는 같은 프레임 오차가 아니다. 새 frame 태그는 GetLastTimeStep 기반 post-actor snapshot의 관측상 프레임 매칭이며 frame 중복/누락이 가능하다. same_frame_pairs 및 active_client_frames로 매칭 범위를 확인한다. GetLastTimeStep 반환 상태와 root transform의 정확한 시점 대응은 UE에서 검증 필요. 매칭이 부족하면 수치 해석을 보류한다.
- 정확한 ShouldReconcile 입력 상태, 롤백 전후 동일 프레임 state 및 resimulation 최종 상태는 다음 단계에서 엔진 트레이스 또는 시뮬레이션 콜백을 통해 직접 확인한다. 이번 패치는 그 내부 값을 직접 획득하지 않는다.
- OnWorldPostActorTick 샘플은 최종 화면 렌더 결과가 아니며, 스무딩 설정 실제 활성화/카메라 Tick 순서 확인이 필요하다. Visual offset 0은 스무딩 미작동의 확정 증거가 아니다.
- 입력은 자동 W/S/release만, 평지, 3회 탐색 시험이다. 지터 폭/고정 지연 수준/손실 수준 세분화, 방향/점프/장애물, 별도 프로세스 검증 및 사용자 체감 검증은 후속 단계다.
- 이 환경에서 UE 빌드/PIE 실행 불가. C++ 순수 일정 및 Python 분석 테스트만 검증했다.

### 단계 12 · `12_MoverDirectionDuration.md`

> 원본: `docs/Research/B_OwnerRecovery/12_MoverDirectionDuration.md`

#### Mover 원인 규명 2차 — 방향/단절 시간 통제 실험

##### 목적
K 시험에서 관찰된 송신 장애와 반전 시 큰 위치 변화의 관계를 독립적으로 검증한다. Mover 기본 이동, Network Prediction, 서버 권위, 시각 스무딩 설정을 변경하지 않는다. 기존 K/N/O는 그대로 유지. J는 입력 생산기에 시험 전용 월드 방향 벡터를 제공한다(Autonomous Proxy만). 서버 입력을 덮거나 transform을 이동시키지 않는다. Enhanced Input 키 매핑의 방향별 차이를 피하기 위해 J에서만 입력 생산기 경로로 직접 전달한다.

##### 실행
CauseResearch 패치 적용 상태에서 ZIP 덮어쓰기, 에디터 종료 후 Development Editor 빌드. Lv_LocalRubberbandCompare, Play As Client, 1 player, Run Under One Process ON, PIE Network Emulation OFF. 빈 평지에서 출발하여 충분한 이동 공간(최대 약 27.5m)을 확보. CMC 입력 매핑이 준비된 뒤 J. 수동 키/마우스 조작 금지. J/N/O/K 재입력으로 취소. AUTO COMPLETE 확인. 정상 상태에서도 화면이 계단형이면 계측/스무딩 문제가 별도로 남는다. 이번 실험은 보정 개선율을 주장하지 않는다.

##### 실험 설계
- 속도 500cm/s (기존 Pawn 설정 유지, 실측 속도 확인), 16개 조건, 각 5회, 총 80회. 회당 7.5초. 새 Pawn과 같은 PlayerStart, 준비 2초 이상. 순서는 각 반복 내 순열과 시작점 순환. 난수 시드 고정 아님. 600초 순수 trial 시간 외 준비 시간 추가.
- t=0 전진, t=2.50 단절(또는 sham), t=2.55 각도 변경(0도는 직진 유지), t=2.50+duration 부근 복구(실제 event 시각 기준), t=5.50 입력 해제, t=7.50 종료. 장애 시작 후 50ms에 방향 변경하는 설계. 실제 이벤트 오차 기록. 짧은 100ms 조건은 특히 스케줄 정확도와 실제 입력 전달 확인 필요.
- N0: 방향 0/45/90/135/180도 (5개), 단절 없음. 정상 관성 대조군.
- TX 100% 손실 0.5초: 같은 5개 각도. 방향 효과.
- TX 100% 손실, 180도: 0.1/0.25/1.0/1.2초 추가(0.5초는 위와 공유). 지속 시간 효과.
- RX 및 BOTH 100% 손실, 0.5초, 180도: 각 1개. 송수신 방향 효과.
- 속도 변화 및 장애물/점프/Enemy는 이후 실험으로 보류. 직접적인 패킷 도착 로그는 없음. 단절 설정 시각과 실제 유실/입력 사용 기간은 다를 수 있음.

##### 결과
Saved/Experiments/LocalRubberbandMoverMatrix/<GUID>/
- auto_events.csv: trial 및 sham/burst/turn/release 실제 wall-clock 이벤트
- samples.csv: 기존 렌더 프레임에 가까운 post-actor 관측값 + script_intent_xyz (J의 실제 의도는 auto_input이 아니라 이 필드)
- mover_rollbacks.csv: 기존 롤백 콜백
- simulation_ticks.csv: 서버/클라 OnPostSimulationTick 콜백, server frame, base/step time, resim/first_resim 플래그, 캐시 GetLastTimeStep, GetLastInputCmd의 이동 벡터, root 위치, 보고 속도. callback과 cache frame/base time이 일치하는 샘플만 비교. GetLastInputCmd가 해당 콜백에 실제로 대응하는지는 실행 후 검증해야 한다. 이 CSV는 ShouldReconcile 인수 자체가 아니라 콜백 시점 관측이며 root와 캐시의 정확한 대응도 별도 확인 대상이다.

`python Scripts/Analysis/analyze_mover_matrix.py "Saved/Experiments/LocalRubberbandMoverMatrix/<GUID>"`

완료/순서/조건/이벤트/샘플 검증. matrix_trial_metrics.csv와 matrix_condition_metrics.csv 생성. 정상 같은 각도 기준 raw 역방향 및 측면 이동량 차이, 최대 시각적 변화, 롤백 포함 구간 최대 root step. 서버와 클라의 동일 frame/base/step 콜백 관측 비교, 최초 비재시뮬레이션 위치와 해당 프레임의 재시뮬레이션 관측 revision을 구분한다. cache_match_fraction 및 frame_match_fraction이 낮으면 비교 보류. 모든 tick 위치 변화는 일반 이동이 섞일 수 있으며 최종 reconcile delta와 동일하지 않다. 정상 대조군과 큰 보정 조건을 구분하여 판단한다.

##### 가설
동일 속도/일정한 방향/장애물 없음에서 상대속도 크기 = 2 V sin(theta/2). 시간에 따른 현재 위치 차이는 상대속도 벡터 적분. 이는 같은 시뮬레이션 프레임의 예측 오차 또는 최종 재조정량과 동일하지 않다. 실제 입력 불일치 시간 및 속도 벡터와 대조하고, 명목 각도/장애 시간에 대한 오차/재조정량의 분포를 추정한다. 먼저 방향, 시간, 송수신 효과를 별도로 비교하고 추후 속도 변화 실험.

##### 엔진 내부 검증 (별도)
공식 API: https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/Mover/UMoverComponent?application_version=5.8 및 FMoverTimeStep. OnPostSimulationTick은 재시뮬레이션 여부와 무관하게 호출된다고 문서화되어 있다. Network Prediction Insights 플러그인과 NetworkPrediction trace 채널을 활용해 입력/상태/롤백 기록을 교차 검증할 수 있다. 에디터에서 Trace 채널 활성 여부를 확인하고 가능하면 Unreal Insights로 같은 시험의 일부를 기록한다. 엔진 내부의 정확한 비교값은 설치된 엔진의 `MoverDataModelTypes.cpp`의 `FMoverDefaultSyncState::ShouldReconcile` 및 NP rollback service 구현을 확인해야 한다. 본 패치는 엔진 파일을 수정하지 않으며 ShouldReconcile 직접 계측은 아직 미완료. 필요시 UE 설치 폴더의 해당 함수 구현과 delegate 선언을 제공하면 직접 계측 설계 가능.

##### 검증 한계
오프라인 Python 단위 테스트 및 순수 C++ 일정 테스트 통과. UE 5.8 설치 환경 없음으로 C++ 빌드/UHT 및 실제 동작 미검증. OnPostSimulationTick의 delegate 인자 및 reflection 캐시 시점은 설치 엔진 확인 필요. OnWorldPostActorTick은 최종 렌더 픽셀 계측 아님. 5회 반복은 초기 추세 탐색용. 실제 사용자 체감이나 전투 판정 검증은 아직 아니다. 새 완화 알고리즘 없음.

### 단계 13 · `13_MoverCorrectionDiagnostic.md`

> 원본: `docs/Research/B_OwnerRecovery/13_MoverCorrectionDiagnostic.md`

#### Mover 보정 진단: 내부 원인 → 실제 상태 변화 → 스무딩 → 조작감 지표

##### 목적과 범위

J 실험(80회)에서 같은 정도의 동일 프레임 위치 차이에도 송신 단절과 양방향 단절의 화면 이동량이 달랐다. 기존 CSV의 `resim` 및 `first_resim`은 모두 0이었다. 이번 H/G 진단은 동일 Mover Pawn의 기존 이동 및 권위 로직을 유지하고, 단계별 위치·입력·시간축·presentation을 관측한다. 새 correction smoothing 알고리즘은 도입하지 않는다.

이 패치는 UE 5.8 공개 API 및 기존 프로젝트 소스에 기반한다. 설치된 UE 엔진의 실제 함수 본문이나 에디터 빌드/런타임은 작성 환경에서 검증할 수 없었다. `ShouldReconcile` 실제 인자와 결과를 직접 후킹하지 않는다. 이를 완료한 것으로 보지 않는다.

##### 1. 실행 (기존 DirectionDuration J 패치 위에 덮어쓰기)

1. 에디터 종료 후 ZIP의 Source/Scripts/docs를 프로젝트 루트에 병합한다. Development Editor 빌드. 맵 재생성 불필요.
2. `Lv_LocalRubberbandCompare`, Play As Client, 클라이언트 1명, Run Under One Process ON, PIE Network Emulation OFF. 키 입력 없이 실행. 기존 N/O/K/J 기능 유지.
3. Project Settings → Network Prediction → Preferred Ticking Policy = Fixed. Fixed Tick Frame Rate, Input Send Count, Maximum Remote Input Fault Limit 등은 모든 그룹에서 동일. 실제 엔진 고정 프레임 설정, 프레임 제한도 유지한다.
4. 아래 3개 세션을 별도로 실행한다. 각 세션은 H 또는 G 한 번 누르면 18회 자동 진행, 다시 누르면 중단. `AUTO COMPLETE` 후 PIE를 멈추고 다음 설정으로 진행한다. 설정 변경을 위해 에디터 재시작이 요구되면 재시작. 실험 중 np.DisableSmoothing은 0 유지.

| 그룹 | Enable Fixed Tick Smoothing | 키 | 카메라 부착 |
|---|---|---|---|
| M0 | OFF | H | Capsule |
| M1 | ON | H | Capsule |
| M2 | ON | G | Mesh (KeepWorldTransform으로 기존 월드 위치 유지 후 부착) |

H/G는 설정을 강제로 바꾸지 않는다. 실제 월드 매니저 설정을 기록하며 Fixed가 아니거나 클라/서버의 smoothing 설정이 다르거나 G에서 OFF이면 중단한다. G는 로컬 카메라 부착만 달라진다. Mesh 회전/부모 변환이 카메라에 미치는 영향까지 포함하는 비교이므로 순수한 위치 추적 효과만으로 단정하지 않는다. 실제 `FinalizeSmoothingFrame` 호출 여부는 별도 내부 트레이스로 검증한다. 화면 기록은 게임 스레드 프레임 끝이지 렌더 스레드 제출/디스플레이의 픽셀 실측이 아니다.

##### 2. 6개 조건 × 3회 × 3그룹 = 54회

- N0_A000: 정상 직진 대조군 (직진의 정상 baseline)
- N0_A180: 정상 반전 대조군
- TX0500_A000: 송신 0.5초 손실 / 직진 유지
- TX0500_A180: 송신 0.5초 손실 / 반전
- BOTH0500_A180: 양방향 0.5초 손실 / 반전
- TX1200_A180: 송신 1.2초 손실 / 반전

기존 J와 같은 7.5초 일정: 2.5초 장애 시작, 2.55초 방향 전환, 5.5초 입력 해제. 실제 설정 적용 시점은 auto_events에 기록. 그룹별 135초 순수 이동, 준비 시간 제외 전체 405초. 각 trial 새 Pawn, 기존 500cm/s 설정, 균형 순서 반복. 정상 직진과 반전을 따로 두기 위해 기존 제안 5조건에 대조군 하나 추가했다. 실제 패킷 도착 시각은 에뮬레이션 설정 시각과 동일하지 않다.

##### 3. 기록 파일

`Saved/Experiments/LocalRubberbandMoverDiagnostic/<GUID>/`

- `auto_events.csv`: 실험 설정, turn, fault, release, 완료. `diag_settings` 행에서 M0/M1/M2를 자동 식별.
- `samples.csv`, `simulation_ticks.csv`, `mover_rollbacks.csv`: 기존 J 호환 계측 (H/G에서도 저장).
- `diagnostic_phases.csv`: 신규 단계별 로그. 전역 엔진 프레임, callback 순번, 벽시계, trial, role, phase.
  - `pre_sim`: 서버/클라의 콜백에 전달된 실제 FMoverInputCmdContext, FMoverTimeStep. 이전 GetLastInputCmd 캐시로 입력을 추정하는 것과 다름.
  - `post_sim`: Tick 콜백과 당시 Root, Mesh, cache frame. 이것은 실제 ShouldReconcile 인자나 시뮬레이션 output 구조체가 아님.
  - `rollback`: 독립 rollback serial, invalidated frame 및 next frame.
  - `finalize`: 클라 `OnPostFinalize`의 sync 상태 위치/속도 및 컴포넌트 위치. 이 이벤트만으로 모든 재시뮬레이션 종료를 단정하지 않음.
  - `post_actor`, `end_frame`: 같은 엔진 프레임의 게임 스레드 단계별 위치 (실제 화면 픽셀은 아님).
  - `np_pending`, `np_offset`, `np_step_ms`: Network Prediction 매니저의 독립적인 로컬 pending frame과 서버 매핑 offset. `cache_frame`과 구분. 프레임 감소 + offset 변화가 관찰되더라도 인과성 확인은 엔진 소스/trace 필요.
  - `np_smoothing`, `np_disable_smoothing`: 실제 월드 설정 및 찾을 수 있는 경우 CVar 값(-1은 미확인).
  - `pending_sync_*`, `presentation_*`, `prev_presentation_*`: Mover backend의 읽기 API로 출력 단계에서 읽은 위치. NA는 읽지 못했거나 해당 상태가 없는 경우(0으로 처리 금지). Presentation은 보간 또는 스무딩 결과일 수 있으나 존재만으로 fixed smoothing 실행이 증명되지는 않음.

`resim`/`first_resim`은 raw 값을 그대로 유지하고 pre와 post 양쪽을 비교. 두 값이 다시 0이면 재시뮬레이션이 없었다고 간주하지 않는다. 롤백 이벤트와 동일 frame/time key의 반복 기록을 별도 관측 지표로 활용. 반복 기록은 엄밀한 재시뮬레이션 플래그가 아니다.

##### 4. 엔진 소스/트레이스 (1~2번의 실제 내부 검증용)

권장: M1에서 PIE 시작 전 에디터 콘솔에 다음 명령을 실행한 뒤 H를 진행한다. 해당 빌드에서 지원되는지 `Trace.Status` 확인. 실행 완료 후 Trace.Stop. 프로젝트 Saved/Profiling의 파일을 보관. 트레이스 오버헤드가 의심되면 별도 진단 세션으로 진행하고 성능 수치와 섞지 않는다.

```
Trace.File MoverDiag_M1.utrace NetworkPrediction,Frame
Trace.Status
# 실험 완료 후:
Trace.Stop
```

Unreal Insights의 Network Prediction Insights plugin (지원 여부 확인)에서 Autonomous Proxy 인스턴스의 Sync/Aux, 입력, receive, rollback, pending frame을 확인한다. 실제 트레이스에 값이 제공되는지 설치 버전에 따라 검증 필요. `np.PrintReconciles 1`은 별도 짧은 진단에서 보조 로그로만 사용 (지원 여부 콘솔 자동완성 확인). 종료 후 `np.PrintReconciles 0`. 로그와 trace 활성화가 성능에 영향을 줄 수 있으므로 정량 비교 실험과 구분한다.

엔진 설치 경로에 있는 소스 위치와 관심 부분을 읽기 전용으로 인덱싱하는 스크립트도 제공한다. 프로젝트 루트에서:

```
python Scripts/Analysis/collect_mover_engine_context.py --context 4
```

기본 엔진 경로는 이전 빌드 로그의 `C:\Program Files\Epic Games\Engines\UE_5.8\Engine`. 다른 경우 `--engine "...\Engine"`. `Saved/Experiments/MoverEngineContext.txt` 생성. 엔진 파일은 변경하지 않는다. 소스/발췌를 공유할 경우 UE 라이선스 및 팀 접근 권한 준수.

실제 내부 비교 인자와 결과가 필요한 경우 디버거/엔진 트레이스에서 다음을 확인한다(실시간 중단은 정량 실험과 분리).

| 파일/함수 | 확인 대상 |
|---|---|
| NetworkPredictionService_Rollback.inl, ShouldReconcile 호출 위치 | 비교 대상 frame, predicted/authority sync 및 aux, 결과, rollback 시작/끝 local frame |
| MoverNetworkPredictionLiaison.cpp, ShouldReconcile/RestoreFrame/FinalizeFrame | SyncState, 위치/속도, 이동 상태, 복원 전후 동일 목표 frame |
| NetworkPredictionWorldManager.cpp | FixedTickState.Offset 변경 원인, PendingFrame 변화, 서비스 실행 순서 |
| MoverComponent.cpp | 콜백에 전달되는 TimeStep의 resim 플래그 생성/전달 위치 |
| NetworkPredictionService_Smooth.inl, UpdateSmoothing/FinalizeSmoothingFrame | 실제 스무딩 서비스 실행, 보간 두 상태/alpha, offset 변화 |
| MoverNetworkPredictionLiaison.cpp, FinalizeSmoothingFrame | 실제 presentation 입력 및 Mesh 반영 여부 |

정확한 내부 코드 순서·실제 비교값·최종 재조정량은 설치된 엔진 소스/trace를 확인하기 전까지 미확정. 디버거가 optimized out으로 값을 표시하지 못하면 소스 엔진 계측/재빌드가 별도로 필요할 수 있다. 기존 엔진 바이너리의 소스를 단순히 수정하는 것은 계측이 되지 않는다.

##### 5. 분석

프로젝트 루트에서 각 세션 폴더를 인자로 전달 (공백 경로는 따옴표):

```
python Scripts/Analysis/analyze_mover_diagnostic.py "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M0_GUID>" "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M1_GUID>" "Saved/Experiments/LocalRubberbandMoverDiagnostic/<M2_GUID>" --out "Saved/Experiments/diagnostic_comparison.csv"
```

18회 순서/완료, 설정, 장애 적용 기간, 단계별 coverage, 순번/프레임 누락을 검사. 누락은 오류로 처리하며 부족한 데이터로 결과를 확정하지 않는다. 각 폴더에 trial/condition metrics 및 interval CSV. 설정이 다르면 그룹 비교를 거부한다. presentation NA는 허용하고 유효 샘플 수 별도 출력.

분석 관계:
- 위치 변화 분해: 동일한 두 관측 시점에서 ΔPvisual = ΔProot + Δ(Pvisual-Proot). 수평 평지에서 사용. 항등식 자체는 보정 원인의 예측 모델이 아니다.
- `pending_delta`, `offset_delta`, `cache_frame_delta`, `rollback_delta` 별도 분류. 프레임 번호의 감소가 모두 rollback이라고 단정하지 않음.
- 동일 pending/offset/cache frame/time의 finalized sync 위치 수정량(관측 proxy). 이것은 실제 엔진 내부 순수 재조정량과 구분.
- 실제 end-frame 최대 Root/Mesh/Camera 이동, presentation–root/mesh 위치 차이, post_actor–end_frame 차이, 역방향/측면 누적 이동, 정상 sham 중앙값 초과량.
- 실제 turn 시점부터 100ms 창 24개, 동일 방향 대조군의 시각적 속도 벡터 중앙값을 빼고 최대 전진 속도 증가/감소, 측면 속도 편차 및 창 단위 가속도 차이를 계산. 정상 fixed tick 계단 이동을 속도 튐으로 세지 않도록 원 프레임 이동량과 병행. 100ms 창은 짧은 스파이크를 평균화하므로 두 지표 필요.
- `visual_root_horizontal_gap_max_cm`은 수평 단순 위치 차이(기본 Mesh의 수평 장착 오프셋이 없는 현 비교 Pawn). 다른 캐릭터/회전 및 base offset에는 별도 보정 필요.

사람이 실제로 느끼는 이질감 기준은 이번 기계적 지표만으로 검증되지 않는다. 이후 주관 평가/영상, 장애물과 전투 실험 필요.

##### 6. 판정 기준

1. 동일 frame/time의 실제 입력 불일치와 rollback/프레임 매핑 변화가 관측되는가? raw resim flags와 이벤트가 일치하는가?
2. 엔진 내부 reconcile 입력/출력 추적이 가능한가? 가능하면 동일 목표 frame의 순수 보정 벡터 C를 도출. 그렇지 않으면 finalized snapshot revision 및 end-frame displacement라는 제한된 지표로 보고.
3. M0/M1에서 평지 정상 이동의 0/8cm 패턴과 Mesh/Presentation 차이, 장애 직후 큰 위치 변화가 달라지는가? M1/M2에서 카메라 차이는 무엇인가? 설정 ON만으로 실행을 보장하지 않음.
4. 보정 크기/방향과 기준 대비 시각적 속도/가속도/반대 이동을 분리 측정. 이로부터 적응형 알고리즘의 목표/제약 설정. 주관적 조작감은 후속 검증.

##### 검증 상태

기존 Matrixx.csv 원본 재분석: 방향 전환 후 2.4초 구간, 30cm 초과 이동 95건 모두 롤백 카운터 증가 구간. 전체 수평 root/mesh 차이는 기록 정밀도 내 0. 새 패치에 대한 실제 UE 빌드와 실행, 엔진 내부 compare/trace, 실험 결과는 미확인. 오프라인 C++ 일정 2개, Python 분석 11개(합성 18-trial 포함) 통과. 합성 데이터는 실제 UE 실험 데이터가 아님.

### 단계 14 · `14_Rubberband_ProblemDiscovery.md`

> 원본: `docs/Research/B_OwnerRecovery/14_Rubberband_ProblemDiscovery.md`

#### 본인 캐릭터 러버밴딩 연구 — 문제 발견 및 원인 규명

- 프로젝트: `GE_AIReplication` / Unreal Engine 5.8
- 연구 대상: C — 본인 캐릭터(Autonomous Proxy)의 러버밴딩 체감 완화
- 정리 기준: 2026-12-05까지 진행한 실험 및 분석
- 문서 상태: 원인 규명 단계의 연구 기록. 자체 적응형 완화의 성능 검증은 후속 단계이다.
- 후속 문서: 15_Rubberband_MitigationAlgorithmPlan.md (당시 문서: `15_Rubberband_MitigationAlgorithmPlan.md`; 현행 ZIP에 없음)

##### 1. 연구 배경 및 문제 정의

멀티플레이 게임에서 클라이언트는 플레이어의 입력에 즉각 반응하기 위해 이동을 예측한다. 서버는 권위 상태를 유지하며, 클라이언트 예측이 서버 상태와 불일치하면 재조정한다. 이때 화면에서 캐릭터가 갑자기 이동하거나 입력과 반대 방향으로 움직이는 러버밴딩이 발생할 수 있다.

본 연구는 다른 캐릭터(Simulated Proxy)를 보는 B 연구와 달리, 직접 조작하는 캐릭터(Autonomous Proxy)를 대상으로 한다. 따라서 화면의 부드러움뿐 아니라 입력 반응성, 카메라 움직임 및 실제 판정 위치와 화면의 일치 정도도 중요하다.

| 구분 | 역할 |
|---|---|
| 서버 Capsule | 권위 이동 및 서버 충돌 판정 |
| 클라이언트 Capsule | 예측 이동, 충돌, 서버 상태 기반 재시뮬레이션 |
| 클라이언트 Mesh | 시각적 표현. Mover 스무딩 적용 대상 |
| Camera | 플레이어가 느끼는 최종 시점 |

서버의 현재 위치와 클라이언트의 현재 위치는 서로 다른 시뮬레이션 시점을 나타낼 수 있다. 따라서 단순한 두 위치의 차이를 곧바로 예측 오차라고 정의하지 않는다.

###### 1.1 연구 진행 원칙

문제 재현 → 자동 관측 → 실험 조건 통제 → 네트워크 요인 분리 → 위치 오차 관계식 → 엔진 내부 재조정 분석 → 기본 완화 기능 검증 → 남은 문제 정의 → 자체 알고리즘 설계 순으로 진행한다. 초기에 제작한 CMC 선형 보정은 탐색용 구현으로 취급하며, 최종 제안 알고리즘의 효과로 간주하지 않는다.

##### 2. STEP 1 — 러버밴딩 재현 환경 구축

**연구 질문:** 본인 캐릭터의 러버밴딩을 일관된 환경에서 재현할 수 있는가?

| 항목 | 설정 |
|---|---|
| 레벨 | `Lv_LocalRubberbandCompare` |
| 실행 | PIE, Play As Client, 클라이언트 1명, Run Under One Process ON |
| 서버 | PIE Dedicated Server |
| 맵 | 장애물 없는 평지, 동일 PlayerStart |
| 네트워크 | PIE 기본 Network Emulation OFF, 실험 코드에서 조건 주입 |
| 비교군 | CMC 기본 / CMC 자체 선형 완화 / Mover |

초기 CMC 완화는 실제 Capsule을 변경하지 않고 Mesh 및 Camera에 최대 200cm의 시각적 오프셋을 적용하고 0.45초 동안 선형으로 해소하였다. Mover는 Epic의 `AnimatedMannyPawn`을 사용하였다.

**결과:** 네트워크 장애 후의 위치 변화를 재현하였으며, 시각적 보정이 순간 이동을 줄일 가능성을 확인하였다. 다만 캐릭터가 보정 중 느려지는 체감 문제가 제기되었다. 이는 이후 입력 의도와 속도 변화까지 측정해야 한다는 문제의 출발점이었다.

##### 3. STEP 2 — 자동 관측 및 정량화

**연구 질문:** 동일한 입력과 장애 일정에서 비교 결과를 수집할 수 있는가?

- O 키 자동 관측: 각 모드 20초. 전진 2초 → 후진 2초 → 정지 1초를 네 번 반복.
- 첫 5초 정상, 6.5 / 11.5 / 16.5초에 각각 1.2초 양방향 100% 패킷 손실 적용.
- 매 회차 동일 출발 위치, 자동 입력, 실제 장애 설정 시각 기록.
- 서버 Capsule, 클라이언트 Capsule, Mesh, Camera, 속도, 입력, 보정 콜백 및 롤백을 CSV로 기록.

###### 3.1 초기 비교 결과

장애별 최대 수평 Mesh 위치 변화량의 평균(3개 장애, 각 모드 한 회차):

| 모드 | 평균 최대 이동량(cm) |
|---|---:|
| CMC 기본 | 357.1 |
| CMC 자체 완화 | 162.1 |
| 초기 Mover | 580.3 |

CMC 자체 완화는 기본 대비 약 54.6% 낮은 순간 이동량을 나타냈다. 다만 오프셋 상한 200cm 때문에 큰 보정의 일부는 즉시 반영되었다. 정상 이동 특성이 다른 Mover와의 직접 우열 비교는 불가능하였다.

**다음 질문:** 이동 시스템 외의 변수를 통제하지 않은 상태에서 결과를 해석할 수 있는가?

##### 4. STEP 3 — 비교 조건 통제 및 Mover 중심 연구 전환

초기 Mover는 별도의 샘플 Pawn으로, CMC와 최대 이동 속도, 카메라, 입력 해석, 애니메이션, 방향 전환 특성이 달랐다. 이에 `ALocalRubberbandMoverPawn`을 제작하여 기존 CMC Blueprint의 이동 및 카메라 설정을 최대한 재사용하였다.

| 비교 항목 | CMC | 초기 Mover | 개선 Mover |
|---|---:|---:|---:|
| 최대 보고 속도(cm/s) | 500 | 800 | 500 |
| 기본 카메라 거리(cm) | 400 | 별도 설정 | 400 |
| 반대 방향 450cm/s 도달 시간(ms) | 367 | — | 92 |

개선 후에도 방향 반전 특성이 달랐으며, Mover의 정상 이동에서는 약 120FPS 관측 시 0cm/8cm의 계단형 변위가 반복되었다. 동일한 속도 설정만으로 이동 시스템의 모든 특성을 일치시킬 수 없다는 사실을 확인하였다.

**결정:** CMC와 Mover의 성능 경쟁보다 동일 Mover Pawn의 기본 동작 및 보정 알고리즘만 변경하는 실험으로 전환한다. 초기 CMC 실험은 탐색 자료로 보존한다. N 키 정상 관측 기능은 구현했으나 이 단계의 보고된 비교는 O 실험 첫 정상 구간을 이용하였다.

##### 5. STEP 4 — 네트워크 조건별 원인 분리 (K 실험)

**연구 질문:** 본인 캐릭터의 러버밴딩에 고정 지연, 지터, 손실, 송신 및 수신 중 무엇이 영향을 주는가?

9개 조건 × 3회, 총 27회. 20초 이동 중 처음 5초는 정상, 이후 조건을 주입한다. TX/RX는 클라이언트 기준 송신/수신이며 지연 값은 에뮬레이션 설정이지 측정 RTT가 아니다.

| 조건 | TX | RX | 롤백 합계 | 최대 Mesh 변위(cm) |
|---|---|---|---:|---:|
| N0 | 정상 | 정상 | 0 | 8 |
| L200_RX | 정상 | 고정 200ms | 0 | 8 |
| L200_TX | 고정 200ms | 정상 | 0 | 8 |
| L100_BOTH | 고정 100ms | 고정 100ms | 0 | 8 |
| J100_300_RX | 정상 | 100~300ms | 0 | 16 |
| J100_300_TX | 100~300ms | 정상 | 30 | 32 |
| P3_RX | 정상 | 3% 손실 | 0 | 8 |
| P3_TX | 3% 손실 | 정상 | 1 | 16 |
| BURST_BOTH | 1.2초 단절 | 1.2초 단절 | 158 | 408 |

기록: 샘플 64,787개, 롤백 이벤트 189회. 최대 Mesh 변위는 조건 적용 이후 연속 관측 샘플의 최대 수평 거리이며 순수 재조정량이 아니다.

###### 5.1 결과 및 해석

- 실험 범위의 고정 지연에서는 롤백이 없었다. 수신 지터에서도 없었으나 송신 지터에서는 매 회 10회 발생하였다.
- 단절 중 클라이언트가 후진해도 서버는 한동안 전진하였다. 통신 복구 후 큰 위치 변화가 발생하였다.
- 30cm를 넘는 순간 이동 47건 모두 동일 관측 간격에서 롤백 증가가 있었다. 이는 관련성을 보여주지만 개별 롤백의 인과적 크기를 확정하지 않는다.
- 원격 캐릭터 B의 수신 지터 중심 결과와 달리, C에서는 입력 전달 장애가 중요한 원인 후보였다. 실제 패킷 도착 및 손실 순서는 직접 기록하지 않았으므로 일반화에 주의한다.

**다음 질문:** 입력 불일치가 지속될 때 이동 방향과 장애 시간이 위치 오차에 어떤 영향을 주는가?

##### 6. STEP 5 — 이동 방향과 단절 시간의 관계 (J 실험)

###### 6.1 이론 모델

서버와 클라이언트의 위치 벡터 차이를 E라고 하면, 동일한 시간축에서 다음 관계가 성립한다.

$$\vec E(t)=\vec P_s(t)-\vec P_c(t),\qquad \dot{\vec E}=\vec V_s-\vec V_c$$

일정한 동일 속력 V, 고정된 방향 차이 θ, 초기 오차 0, 장애물 없음, 실제 입력 불일치 기간 T를 가정하면 추가 위치 차이 D는 다음과 같다.

$$D=2VT\sin(\theta/2)$$

이는 위치 차이 누적에 관한 이상화 모델이다. 명목 단절 시간은 실제 입력 불일치 시간과 다를 수 있으며, 이 값이 곧 엔진의 재조정량 C라는 뜻은 아니다.

###### 6.2 실험 설계

16조건 × 5회 = 80회. 속도 500cm/s, 회당 7.5초. 2.50초 단절 시작(또는 sham), 2.55초 방향 변경, 5.50초 입력 해제. 키 입력 대신 실험용 월드 방향 벡터를 Mover 입력 생산기에 공급한다. 서버 입력이나 transform은 직접 수정하지 않는다.

| 실험군 | 조건 |
|---|---|
| 정상 대조군 | 0/45/90/135/180° |
| TX 단절 방향 비교 | 0.5초, 같은 다섯 각도 |
| TX 단절 시간 비교 | 180°, 0.1/0.25/0.5/1.0/1.2초 (0.5초 공유) |
| 방향별 장애 비교 | RX/BOTH 각각 0.5초, 180° |

###### 6.3 실측 — 방향별 변화

송신 단절 0.5초, 각 조건 5회 평균:

| 방향 | 동일 프레임 최대 위치 차이(cm) | 최대 Mesh 변위(cm) | 롤백 횟수 |
|---:|---:|---:|---:|
| 0° | 0.005 | 24.0 | 13.4 |
| 45° | 146.95 | 21.1 | 27.8 |
| 90° | 271.53 | 22.6 | 27.2 |
| 135° | 363.64 | 29.6 | 27.8 |
| 180° | 393.60 | 32.0 | 28.2 |

조건 평균에 사인 함수를 적합한 결과는 $D\approx391.1\sin(\theta/2)$, R² 약 0.9996, RMSE 약 2.97cm였다. 높은 적합도는 이 다섯 조건에 대한 결과이며 독립 검증이나 다른 속도에 대한 일반화는 아니다.

정상 대조군의 동일 프레임 수평 위치 차이는 기록 정밀도 내 0이었다. 0° 단절에서도 롤백이 발생하므로 롤백 횟수만으로 위치 오차나 튐을 판단할 수 없다.

###### 6.4 실측 — 단절 시간별 변화

TX 단절, 180° 반전, 각 조건 5회 평균:

| 단절 시간(s) | 동일 프레임 최대 위치 차이(cm) | 최대 Mesh 변위(cm) | 롤백 횟수 |
|---:|---:|---:|---:|
| 0 | 0 | 8 | 0 |
| 0.1 | 0 | 8 | 0 |
| 0.25 | 144.0 | 30.4 | 7.6 |
| 0.5 | 393.6 | 32.0 | 28.2 |
| 1.0 | 630.4 | 212.8 | 49.6 |
| 1.2 | 726.4 | 360.0 | 57.4 |

0.1초의 짧은 장애는 이번 설정에서 흡수되었다. 0.5초까지는 위치 차이에 비해 최대 순간 변위가 작았으나, 1초 이상의 장애에서 크게 증가하였다. 단절 시간과 튐 크기가 단순 선형 관계가 아님을 확인하였다.

###### 6.5 실측 — 송수신 방향별 변화

0.5초 단절, 180° 반전:

| 조건 | 동일 프레임 최대 위치 차이(cm) | 최대 Mesh 변위(cm) | 롤백 횟수 |
|---|---:|---:|---:|
| 정상 | 0 | 8 | 0 |
| RX | 0 | 8 | 0 |
| TX | 393.6 | 32.0 | 28.2 |
| BOTH | 412.8 | 155.2 | 14.4 |

TX와 BOTH의 위치 차이는 비슷하지만 최대 Mesh 변위는 약 4.9배 달랐다. 서버 상태 수신 여부와 재조정 과정이 중요한 추가 요인이다.

###### 6.6 계측상의 발견

71,992개 위치 샘플과 108,077개 시뮬레이션 콜백, 1,267회 롤백을 수집하였다. `resim`과 `first_resim` 플래그는 모두 0으로 기록되었다. 동일 프레임 반복 기록으로 보완했지만 최초 관측이 항상 최초 예측을 의미하지는 않는다. 동일 프레임 비교는 콜백 상태의 사후 매칭이며 실제 `ShouldReconcile()` 인자는 아니다.

또한 대규모 위치 변화 때 서버 기준 프레임 번호가 감소했다. 프레임 진행과 서버 번호 매핑을 분리해야 한다는 후속 과제가 발생하였다.

**다음 질문:** 실제 Mover 내부 재조정 과정에서 큰 보정이 발생하는 원인은 무엇인가?

##### 7. STEP 6 — Mover 및 Network Prediction 내부 분석 (H/G 진단)

###### 7.1 환경 및 계측 강화

6조건(정상 직진/반전, TX 0.5초 직진/반전, BOTH 0.5초 반전, TX 1.2초 반전) × 3회 × 3그룹 = 54회. Fixed 60Hz 설정, Input Send Count 6, Maximum Remote Input Fault Limit 6을 유지하였다.

서버/클라이언트의 `pre_sim`, `post_sim`, `rollback`, `finalize`, `post_actor`, `end_frame`을 기록하였다. 실제 전달 입력, 로컬 `PendingFrame`, 매핑 `Offset`, Pending/Presentation 상태와 Mesh/Camera 위치를 구분하였다. 48,591개 위치 샘플, 307,520개 단계별 계측 기록, 1,027회 롤백이 보고되었다.

###### 7.2 입력 버퍼와 프레임 매핑

확보한 실제 UE 5.8 소스의 `NetworkPredictionService_Input.inl` 및 `NetworkPredictionSerialization.h`에는 서버 입력 부족 시 기존 입력을 사용하고 누락 입력 및 버퍼 상태를 처리하는 경로가 존재한다. 개별 패킷이 어느 분기를 통과했는지까지 직접 추적한 것은 아니다.

`NetworkPredictionSerialization.h` (458행):

```cpp
TickState->Offset = ServerFrame - LastConsumedInputFrame - 1;
```

서버 기준 프레임은 로컬 프레임과 Offset의 합으로 표현된다.

$$F_{server}=F_{local}+Offset$$

M0 실험 10의 실제 관측 사례:

| 항목 | 이전 | 이후 | 변화 |
|---|---:|---:|---:|
| PendingFrame | 5199 | 5199 | 0 |
| Offset | 366 | 323 | -43 |
| 서버 기준 프레임 | 5565 | 5522 | -43 |
| Capsule X(cm) | 966.91 | 1326.91 | +360 |

54회 진단의 분석 구간 15,491개 간격에서 최종 로컬 프레임 후퇴는 0건, 서버 기준 프레임 후퇴는 13건이었다. 이전에 관측한 프레임 후퇴는 최종 로컬 진행의 역행이 아닌 프레임 대응 관계 변경으로 설명된다. 롤백 중 일시적인 내부 후퇴와는 구분한다.

###### 7.3 재조정 판단 및 플래그 문제

`MoverDataModelTypes.cpp`의 `FMoverDefaultSyncState::ShouldReconcile()`은 위치 허용오차 5cm를 사용한다(성분별 `FVector::Equals` 비교). 이동 기반 객체 및 다른 Sync/Aux 상태 역시 재조정에 관여하므로 모든 롤백을 위치 오차 5cm 하나로 설명하지 않는다.

`MoverNetworkPredictionLiaison.cpp`의 시뮬레이션 경로에서 Mover TimeStep의 frame/base time/step을 설정하나 재시뮬레이션 플래그를 전달하지 않는 경로를 확인하였다. 따라서 콜백의 raw flag가 0인 것은 재시뮬레이션 부재의 증거가 아니다.

###### 7.4 예측 오차와 재조정량의 구분

- 예측 오차: 서버 권위 상태와 클라이언트 예측 상태의 동일 시뮬레이션 시점 차이.
- 순수 재조정량: 동일 목표 시점의 재시뮬레이션 전후 위치 차이 C.
- 관측 변위: 연속 화면 프레임 사이의 위치 변화. 정상 이동, 여러 틱 진행, 재조정이 섞일 수 있다.

동일 목표 상태 수정량은 대체로 최대 32cm(전체 최대 48cm), Offset 증가 동반 큰 변위는 약 152~160cm, 감소 동반 큰 변위는 약 352~384cm로 보고되었다. 서로 다른 유형의 보정이 존재한다. 다만 모든 엔진 이벤트의 `ShouldReconcile` 인자 및 순수 C를 직접 분리하는 작업은 아직 완료하지 않았다.

##### 8. STEP 7 — Mover 기본 스무딩 및 Camera 검증

###### 8.1 비교군

| 그룹 | Fixed Tick Smoothing | Camera 추적 | 실행 |
|---|---|---|---|
| M0 | OFF | Capsule | H |
| M1 | ON | Capsule | H |
| M2 | ON | Mesh | G |

각 그룹 18회, 모두 완료. 동일 Pawn을 사용하고 설정을 분리한 PIE 세션에서 실행하였다.

###### 8.2 스무딩 원리

`NetworkPredictionService_Smooth.inl`의 Fixed Smoothing은 남은 시간과 TimeStep을 이용해 Alpha를 결정하고 최근 두 상태를 보간한다.

$$P_{visual}=(1-\alpha)P_{previous}+\alpha P_{current}$$

`UMoverComponent::FinalizeSmoothingFrame()`을 통해 시각적 컴포넌트에 반영한다. 소스 주석에는 reconcile 이후의 보정 스무딩을 향후 개선할 수 있다고 명시되어 있다. 현재 조사한 경로에서 별도의 장시간 위치 오차 수렴 정책은 확인되지 않았다.

###### 8.3 실측 — Mesh 최대 순간 변위

각 조건 3회 중앙값(cm):

| 조건 | M0 | M1 | M0→M1 감소율 |
|---|---:|---:|---:|
| 정상 직진 | 8.0 | 4.17 | 47.9% |
| TX 0.5초 직진 | 24.0 | 12.5 | 47.9% |
| TX 0.5초 반전 | 32.0 | 20.83 | 34.9% |
| BOTH 0.5초 반전 | 160.0 | 79.17 | 50.5% |
| TX 1.2초 반전 | 368.0 | 183.34 | 50.2% |

기본 스무딩은 실제 작동했으며, 정상 틱 계단 현상 및 큰 보정의 순간 변위를 줄였다. 그러나 큰 위치 변화도 짧은 틱 보간에 분산시키므로 수십 ms 안에 수백 cm의 이동이 남을 수 있다.

###### 8.4 실측 — Camera 추적 영향

TX 1.2초 반전, 각 조건 중앙값(cm):

| 그룹 | Mesh 최대 변위 | Camera 최대 변위 |
|---|---:|---:|
| M0 | 368 | 368 |
| M1 | 183.34 | 360 |
| M2 | 187.5 | 187.5 |

Mesh만 스무딩한 M1에서는 Camera 튐이 남았다. Camera도 시각적 위치를 추적한 M2에서 함께 감소하였다. 카메라 부착에 따른 부모 회전의 영향은 별도로 검증할 필요가 있다.

M2의 한 사례에서 Capsule은 384cm 순간 이동하였으며 Mesh는 초기에 기존 위치 부근에 남았으나 약 42ms 안에 새 위치 부근으로 이동하였다. Mesh의 최대 프레임 변위도 195.84cm였다. 큰 보정의 완화 시간이 부족하다는 문제를 보여준다.

##### 9. STEP 8 — 조작 이질감의 정량적 모델 및 기본 기술의 한계

###### 9.1 위치 및 속도 관계

수평 평지에서 기본 Mesh 장착 오프셋을 제외한 시각적 오차를 E_visual이라고 하면 다음은 위치 관계의 항등식이다.

$$\vec P_{visual}=\vec P_{capsule}+\vec E_{visual}$$
$$\vec V_{visual}=\vec V_{capsule}+\dot{\vec E}_{visual}$$

정상 이동 벡터에 보정 벡터 C가 시간 T 동안 일정하게 분산된다는 단순화된 가정에서는 다음 근사식을 얻을 수 있다.

$$\vec V_{visual}\approx\vec V_{move}+\frac{\vec C}{T}$$

이 식은 B 연구의 D/τ 모델과 연결된다. 다만 B의 지수형 시간 상수 τ와 일정 속도 선형 보정의 전체 수렴 시간 T는 동일하지 않다. C에서는 전방·후방·측면 방향의 보정이 각각 급가속·급감속/역방향·측면 미끄러짐으로 나타날 수 있다.

예시(실측 아님): 정상 500cm/s, C=150cm, T=0.45초라면 전방 보정 속력 833.3cm/s, 후방 166.7cm/s, 수직 600.9cm/s이다.

###### 9.2 실측 — 입력 의도 및 카메라 지표

TX 1.2초 반전, M0/M2 비교(조건 중앙값):

| 지표 | M0 | M2 | 감소율 |
|---|---:|---:|---:|
| Mesh 최대 변위(cm) | 368 | 187.5 | 49.0% |
| Camera 최대 변위(cm) | 368 | 187.5 | 49.0% |
| 정상 대조군 제외 입력 반대 이동량(cm) | 944 | 725.6 | 23.1% |
| 100ms 기준 최대 입력 방향 속도 부족량(cm/s) | 4114 | 3987 | 3.1% |

순간 변위 감소율만으로 조작감 개선율을 주장할 수 없다. 기본 스무딩은 한 프레임의 튐을 줄이지만 입력과 반대되는 움직임은 상당 부분 남았다. 100ms 속도는 짧은 스파이크를 평균화하므로 프레임 변위와 함께 평가한다.

###### 9.3 실측 — 판정 위치와 표시 위치의 괴리

TX 1.2초 반전의 최대 수평 Capsule–Mesh 괴리 중앙값은 M0=0cm, M1=349.66cm, M2=260.16cm였으며, 개별 실험의 최대값은 384cm였다.

시각적 스무딩은 위치 괴리를 허용한다. 실제 게임에서는 벽 관통, 보이지 않는 충돌, 피격 표시 불일치 등이 발생할 수 있다. 현재는 평지 관측이므로 이 게임플레이 문제들이 실제 발생했다는 의미는 아니다.

##### 10. 종합 결론 및 최종 문제 정의

```mermaid
flowchart TD
    A[송신 장애 및 입력 전달 불일치] --> B[서버와 클라이언트 이동 결과 차이]
    B --> C[위치 오차 누적]
    C --> D[입력 버퍼 처리와 Offset 재조정]
    D --> E[Rollback 및 Resimulation]
    E --> F[클라이언트 Capsule 위치 변화]
    F --> G[Fixed Tick Smoothing]
    G --> H[Mesh 및 Camera 위치 변화]
    H --> I[남은 급가속·감속·역방향 이동 및 위치 괴리]
```

위 흐름은 실측 및 엔진 소스를 종합한 주요 원인 경로이며 모든 장애가 동일 순서와 분기를 거친다는 뜻은 아니다.

| 해결 목표 | 기본 Mover에서 발견한 문제 |
|---|---|
| 시각적 부드러움 | 큰 보정도 짧은 보간에 반영됨 |
| 조작 반응성 | 입력과 반대되는 이동 및 속도 부족이 충분히 줄지 않음 |
| 공간적 일관성 | 스무딩 중 Capsule–Mesh 괴리 발생 |
| 서버 권위 | 유지해야 할 전제이며 시각 보정이 실제 이동을 바꾸면 안 됨 |

후속 연구는 정상적인 Fixed Tick Smoothing을 유지하면서 큰 위치 재조정의 추가 시각적 변위를 이동 방향, 오차 및 환경에 따라 제어하는 방법을 개발한다. 구체적인 알고리즘 설계는 별도 후속 문서를 참조한다.

##### 11. 연구 범위, 검증 상태 및 데이터 출처

주요 원인 규명 실험은 K 27회 + J 80회 + H/G 54회 = **161회**이다. 초기 ABC 비교와 환경 개선 실험은 제외한다. 현재 완료된 것은 문제 재현 및 원인 규명, 기본 스무딩의 초기 성능 검증이다. 실제 순수 재조정량의 전 이벤트 직접 계측, 주관적 체감 평가, 장애물/전투 및 별도 프로세스 환경 검증은 남아 있다.

| 자료 | 역할 |
|---|---|
| `09_AutomaticObservation.md`, `10_MoverParity.md` | 자동 관측 및 환경 통제 설계 |
| `11_MoverCauseResearch.md` | K 실험 조건과 계측 정의 |
| `12_MoverDirectionDuration.md`, `Matrixx.zip` | J 실험 설계 및 원시 데이터 |
| `13_MoverCorrectionDiagnostic.md`, 최신 `Trials.zip` | H/G 진단 설계 및 원시 데이터 |
| 최신 `Trials.zip` 내 `MoverEngineSource.zip` | 실제 UE 5.8 엔진 소스 |
| `러버밴딩 체감 완화 (B) 실험 정리.pdf` | 원격 캐릭터 연구의 방법론 및 비교 참고 |

최신 진단 세션 식별자: M0 `A9CA0D6E436F940D171C5BB1672DE8F9`, M1 `C8E808F14BF8AF4062906E9A79FBB6D5`, M2 `E2A1801E4D7D93BC3B6C1BA15E04D548`. 각 세션의 `auto_events.csv`에서 설정과 정상 완료 기록을 확인하였다.

이 문서는 기존 대화에서 보고한 분석 수치를 연구 순서에 따라 정리한 것이다. 작성 시 실험 설계 문서, 최신 ZIP의 완료 기록과 엔진 소스의 주요 상수를 다시 확인했으나 전체 원본 CSV를 처음부터 재분석하지 않았다. 이전 K/ABC의 `Trials.zip`은 최신 동명 ZIP과 구별해야 한다. 통계값은 조건 평균/중앙값/최대값을 구분하여 기록하였다. 실측은 PIE 단일 프로세스, 평지, 본인 캐릭터 1명, 주로 500cm/s라는 범위에 한정된다. 체감 관련 지표는 주관적 조작감 자체가 아닌 대리지표이다.

### 단계 15 · `15_Rubberband_MitigationAlgorithmPlan.md`

> 원본: `docs/Research/B_OwnerRecovery/15_Rubberband_MitigationAlgorithmPlan.md`

#### 본인 캐릭터 러버밴딩 연구 — 적응형 완화 알고리즘 설계 및 검증 계획

- 프로젝트: `GE_AIReplication` / Unreal Engine 5.8 / Mover + Network Prediction
- 대상: Autonomous Proxy의 Mesh 및 Camera 위치 보정
- 정리 기준: 2026-12-05
- 상태: **후속 연구 설계안. M3~M5는 미구현·미검증.**
- 선행 문서: 14_Rubberband_ProblemDiscovery.md (당시 문서: `14_Rubberband_ProblemDiscovery.md`; 현행 ZIP에 없음)

##### 1. 설계 배경

앞선 161회 주요 원인 규명 실험에서 본인 캐릭터는 송신 장애 및 방향 전환으로 위치 오차가 증가하고, 입력 버퍼 처리와 프레임 매핑 변경 및 재시뮬레이션을 통해 큰 Capsule 위치 변화가 발생할 수 있음을 확인하였다. Mover의 기본 Fixed Tick Smoothing은 정상 틱의 끊김과 큰 순간 변위를 줄이지만, 큰 재조정까지 충분히 긴 시간에 분산하지는 않는다.

TX 1.2초 단절·180° 반전에서 기본 스무딩 OFF(M0)와 Mesh/Camera 연동(M2)의 비교 결과는 다음과 같다(조건별 3회 중앙값).

| 지표 | M0 | M2 | 감소율 |
|---|---:|---:|---:|
| Mesh 최대 프레임 변위(cm) | 368 | 187.5 | 49.0% |
| Camera 최대 프레임 변위(cm) | 368 | 187.5 | 49.0% |
| 정상 대조군 초과 역방향 이동량(cm) | 944 | 725.6 | 23.1% |
| 100ms 기준 최대 입력 방향 속도 부족량(cm/s) | 4114 | 3987 | 3.1% |
| 최대 Capsule–Mesh 수평 괴리(cm) | 0 | 260.16 | 증가 |

M2가 앞으로 자체 알고리즘을 평가할 **주요 기준선**이다. 스무딩 OFF만 비교하면 기존 엔진 기능으로 얻을 수 있는 개선까지 새 알고리즘의 성과로 오인할 수 있다.

##### 2. 연구 목표와 범위

서버 권위 및 기존 Mover의 예측·충돌·재시뮬레이션은 유지하며, 큰 위치 재조정의 시각적 영향만 적응적으로 해소한다. 목표는 다음 세 가지의 균형이다.

1. 시각적 연속성: Mesh/Camera의 순간 변위, 급가속·급감속을 줄인다.
2. 조작 반응성: 플레이어의 현재 이동 의도와 반대되거나 불필요한 측면 이동을 줄이고, 정상 입력 반응을 유지한다.
3. 공간적 일관성: Capsule–Mesh 위치 괴리의 크기와 지속 시간, 벽 관통 위험을 제한한다.

###### 2.1 비목표

- 서버의 권위 위치를 클라이언트에 맞춰 이동시키지 않는다.
- 클라이언트 Capsule의 롤백 결과를 지연하거나 별도 위치 보간하지 않는다.
- Mover의 입력 버퍼, 재조정 허용 오차, 프레임 매핑을 초기 완화 실험에서 변경하지 않는다.
- 네트워크 장애 자체를 예방하는 알고리즘이나 B 연구의 원격 캐릭터 보간을 대체하지 않는다.
- 모든 상황에서 튐을 완전히 없앤다고 가정하지 않는다. 충돌 및 오차 제한과 부드러움은 상충할 수 있다.

##### 3. 제안 구조 (가칭 IA-CS)

Input-Aware Correction Smoothing(IA-CS)은 현재 입력 및 실제 위치 변화에 따라 추가 시각적 오프셋의 수렴 속도를 조절하는 연구용 명칭이다.

```mermaid
flowchart TD
    A[Server Authority] --> B[Client Capsule / Mover Prediction 및 Resimulation]
    B --> C[기존 Fixed Tick Smoothing]
    C --> D[기준 시각 위치 BaseVisual]
    D --> E[추가 Correction Offset]
    F[입력 의도·오차·속도·환경] --> E
    E --> G[최종 Mesh와 Camera]
```

개념적인 컴포넌트 계층 후보:

```text
Capsule (Mover UpdatedComponent / 실제 충돌)
└── BaseVisual (Mover PrimaryVisualComponent)
    └── CorrectionRoot (연구용 추가 오프셋)
        ├── Mesh (기존 장착 변환 유지)
        └── CameraBoom / Camera (기존 시점 설정 유지)
```

Mover와 자체 알고리즘이 동일 컴포넌트의 transform을 번갈아 덮어쓰지 않도록 분리한다. 위 계층은 설계 후보로서, 실제 UE 5.8의 PrimaryVisualComponent 제약과 애니메이션·카메라 부착 및 Tick 실행 순서를 소스와 런타임에서 검증한 뒤 채택한다. 필요 시 동등한 별도 컴포넌트 구조를 사용한다. Camera 회전 입력은 지연시키지 않고 위치 추적만 완화하는 것을 우선한다.

###### 3.1 구현 전 필수 검증

- 추가 오프셋 0일 때 M2와 위치·카메라·애니메이션 동작이 일치하는가?
- 기존 Mover 스무딩의 최종 위치가 반영된 이후에 추가 오프셋을 계산하는가?
- 롤백 콜백과 확정 상태를 묶어 재조정을 한 번만 처리할 수 있는가? raw `resim` 플래그만 의존하지 않는다.
- Mesh/Camera의 시각적 보정이 Capsule transform, 입력 생산기, Sync/Aux 및 서버 복제에 영향을 주지 않는가?
- 로컬 제어 Pawn에서만 동작하며 서버와 Simulated Proxy에는 적용되지 않는가?

##### 4. 보정 대상 및 수학적 정의

동일한 목표 시뮬레이션 시점의 재계산 전후 차이 C는 순수 재조정량이다. 엔진 내부 비교 인자에 접근할 수 없는 경우에는 같은 목표 프레임의 확정 상태 수정량 및 최종 시각 위치 변화량을 보정 이벤트의 관측 대리값으로 사용하되 순수 C라고 부르지 않는다.

다음 기호를 구분한다.

| 기호 | 의미 |
|---|---|
| P_c | 현재 Capsule 위치 |
| P_b | Mover의 기본 스무딩을 적용한 기준 시각 위치 |
| P_v | 자체 알고리즘 이후 최종 시각 위치 |
| E | 추가 시각 오프셋 (P_v - P_b) |
| D | 현재 해소해야 하는 추가 오프셋의 반대 벡터 (-E) |
| C | 동일 목표 시점의 순수 재조정 벡터 또는 명시적으로 구분한 관측 대리값 |
| V_b | 기준 시각 이동 속도(재조정 성분과 정상 이동 구분) |
| U | 추가 시각 오프셋을 변화시키는 보정 속도 |
| I | 현재 입력 방향의 정규화 벡터(정지 시 별도 처리) |

기본 Mesh 장착 변환을 제거한 공통 기준점에서:

$$P_v=P_b+E,\qquad V_v=V_b+\dot E$$

시각적 위치의 불연속을 보완할 필요가 있는 경우, 보정되지 않았을 가상 연속 위치를 기준으로 E를 갱신하고 시간에 따라 E를 0으로 수렴시킨다. P_b가 계속 이동하므로 과거 고정 좌표를 추적하지 않는다.

###### 4.1 보정 이벤트 시 초기화와 재타깃팅

이상적인 연속 위치(기존 표시 위치에 정상 이동분을 더한 값)를 $P_{continuous}$라고 하면 다음과 같은 초기값을 사용할 수 있다.

$$E_{new}=P_{continuous}-P_{b,new}$$

이를 통해 기존에 남아 있던 오프셋도 반영된다. 단순히 매 롤백마다 이전 보정량 C를 더하는 방식은 중복 반영과 발산을 일으킬 수 있으므로 피한다.

Mover 기본 보간이 큰 재조정을 수 프레임에 걸쳐 전달할 수 있다는 점이 중요하다. Capsule 보정 직후의 큰 C를 Mesh에 즉시 역오프셋으로 적용하면 아직 움직이지 않은 Mesh가 오히려 튈 수 있다. 따라서 최종 기준 시각 위치에서 실제로 나타난 불연속을 계측하고, 확정된 보정 이벤트의 표시 영향이 전달되는 동안만 이를 흡수하는 방식을 우선 검증한다. 정상 보간 이동과 재조정 이동을 정확히 분리하기 어려운 경우 분류 오차를 로그에 남긴다.

##### 5. 단계별 구현안

###### 5.1 M3 — 보정 거리 기반 적응형 수렴

**가설 H1:** 고정 시간 보정보다 실제 오프셋 크기에 따른 수렴률 조정이 다양한 보정 크기에 대한 시각적 변위를 줄일 수 있다.

일정 보정 속도 모델에서 보정 거리 |D|와 허용 보정 속도 U_max의 관계는 다음과 같다.

$$T_{min}=\frac{|D|}{U_{max}}$$

매 프레임 D의 방향으로 제한된 거리만큼 오프셋을 해소한다. 예를 들어 U_max=100cm/s이면 50cm에는 최소 0.5초, 300cm에는 최소 3초가 필요하다(가속도 제한 없음, 추가 롤백 없음 가정). 이는 이론 예시이지 최적값이 아니다.

고정 시간 선형 보정은 비교 대조군으로 추가한다. 과거 CMC 0.45초 설정을 참고할 수 있으나 Mover에서 재구현해 동일 기준 오프셋과 안전 정책으로 비교해야 한다.

M3의 초기 구현은 다음 단계로 나눈다.

- 보정 이벤트 없을 때 E=0이면 M2 동작을 유지한다.
- 보정 발생 시 실제 표시 불연속을 기준으로 E를 설정한다.
- 일정 또는 제한된 보정 속도로 현재 P_b를 따라가며 E를 줄인다.
- 새로운 보정 시 현재 표시 위치 기준으로 재타깃팅하고, 가속도 및 오프셋 제한을 적용한다.

###### 5.2 M4 — 이동 방향 및 입력 의도 기반 수렴

**가설 H2:** 같은 보정 거리에서도 전방·후방·측면 보정의 허용률을 다르게 설정하면 입력 반대 이동, 급감속 및 측면 미끄러짐을 줄일 수 있다.

D를 입력 방향 I에 평행한 부분과 수직인 부분으로 나눈다.

$$d_{\parallel}=D\cdot I,\quad D_{\parallel}=d_{\parallel}I,\quad D_{\perp}=D-D_{\parallel}$$

정상 직진 속도 V_ref에서 허용할 전방 가속률 r_plus, 후방 감속률 r_minus, 측면 보정률 r_side를 정의한다. 예를 들어 정상 이동 중 보정 속도의 입력 방향 성분은 아래 범위에 있도록 시도한다.

$$-r_{minus}V_{ref}\le U\cdot I\le r_{plus}V_{ref}$$
$$|U_{\perp}|\le r_{side}V_{ref}$$

단순한 하한 추정은 다음과 같다(분리된 방향 성분을 동시에 일정 속도로 해소하는 경우).

$$T_{min}=\max\left(\frac{|d_{\parallel}|}{U_{\parallel,max}},\frac{|D_{\perp}|}{U_{\perp,max}}\right)$$

정상 이동 속도나 입력 방향이 시간에 따라 달라지면 해당 값도 매 프레임 재계산해야 한다. 보정 속도의 벡터 가속도를 제한하여 갑작스러운 속도 변화를 방지한다. 기존 보정 속도와 남은 오프셋을 보존하되 목표 변경·오버슈트에 대응한다.

| 상황 | 정책 후보 |
|---|---|
| 시각 위치가 이동 방향 앞에 있음 | 정상 이동에 비해 시각적으로 감속하여 뒤쪽 오차 수렴 |
| 시각 위치가 이동 방향 뒤에 있음 | 제한된 시각적 가속으로 따라잡기 |
| 오차가 측면에 있음 | 측면 속도 제한, 전진 입력 반응 우선 |
| 입력 방향 전환 | 새 방향으로 투영 재계산, 보정 속도 급변 제한 |
| 입력 해제 | 별도의 정지 상태 수렴률. 분모가 0이 되지 않게 처리 |
| 연속 롤백 | 현재 표시 위치 기준 재타깃팅, 중복 오프셋 적용 금지 |
| Capsule 자체가 잘못된 방향으로 진행 | 시각 보정으로 완전히 감출 수 없음을 인정, 오차 제한과 함께 평가 |

주의: 보정 속도 제한은 Capsule의 실제 이동을 바꾸지 않는다. V_b가 이미 큰 보정으로 급변하거나 입력 반대 방향이라면 단순 U 제한만으로 최종 V_v의 입력 방향을 보장할 수 없다. 이 경우 목표 속도와 오프셋 제약의 충돌을 기록하고 안전 정책으로 전환한다.

###### 5.3 M5 — 공간 및 환경 기반 보정

**가설 H3:** 위치 괴리 및 충돌 환경에 따라 수렴률을 조절하면 시각적 튐 완화와 공간적 일관성의 균형을 개선할 수 있다.

전체 수평 위치 괴리는 Mover의 기본 오프셋까지 포함해야 한다.

$$G=|P_v-P_c|$$

장착 기준 오프셋과 회전, 이동 기반 객체의 영향을 제거한 공통 좌표계에서 계산한다. 추가 E만 제한하면 기본 스무딩 때문에 발생한 괴리를 놓칠 수 있다.

- G_max: 허용 최대 표시–판정 괴리.
- T_max: 허용 최대 수렴 시간. 반복 보정이 들어와도 무한히 연장되지 않도록 에피소드 단위 지속 시간을 추적한다.
- 시각적 이동 경로 검사: Capsule 크기 또는 별도 시각적 proxy를 이용한 Sweep/Overlap으로 후보 표시 위치 및 경로의 유효성 검증. 실제 충돌 상태 및 서버 판정을 변경하지 않는다.
- 안전 경로가 없거나 Capsule과 Mesh 사이에 벽이 생기면 더 빠른 정렬 또는 부분/즉시 보정을 허용한다. 시각적 관통 위험과 급변을 별도 기록한다.
- 점프/낙하/텔레포트/이동 기반 객체 변경 및 Pawn 재생성은 상태별 예외 처리가 필요하다. 초기 평지 실험에는 섞지 않는다.

###### 5.4 제약이 서로 충돌하는 경우

예를 들어 300cm 오차를 0.3초에 해소해야 한다면 최소 평균 보정 속도는 1,000cm/s이다. 100cm/s 보정 제한과 0.3초 수렴 제한을 동시에 만족할 수 없다. 더구나 정상 속도가 500cm/s라면 후방 보정이 역방향 이동을 유발할 수 있다.

이 경우 모든 제약을 만족한다고 가정하지 않는다. 연구용 정책 우선순위는 **서버 권위/실제 충돌 불변 → 시각적 공간 안전 및 최대 괴리 → 수렴 시간 → 가능한 범위에서 속도·가속도 연속성**을 초기 후보로 둔다. 필요시 부분 즉시 보정 또는 강제 정렬을 적용하고, 제약 위반 빈도와 크기를 성능 지표로 보고한다. G_max와 T_max의 실제 값은 실험을 통해 결정한다.

##### 6. 구현 절차 및 계측

###### 6.1 권장 의사코드 (실제 C++ 구현 아님)

```text
OnCorrectionRelatedEvent:
    mark event / capture previous presentation and state
    associate rollback, finalize, frame mapping, simulation identifiers

AfterMoverPresentationUpdate(dt):
    read capsule, baseVisual, input intent, normal movement estimate
    if a confirmed correction affects baseVisual this frame:
        estimate continuous visual position (including normal motion)
        rebase extraOffset from continuous visual and new baseVisual
    if no correction and extraOffset is zero:
        leave Mover baseline unchanged
        return
    choose desired correction velocity from -extraOffset and mode
    apply direction-dependent speed / acceleration limits if M4 or M5
    advance offset without overshooting zero
    if M5: enforce spatial/time constraints and inspect visual path
    if infeasible: use logged fallback / partial or immediate alignment
    apply only to local CorrectionRoot
    record base and final Mesh/Camera and all policy decisions
```

이 의사코드는 목표 구조를 표현한다. 이벤트 결합, 실제 입력·정상 이동량 추정, Tick 순서, 회전 기준 및 네트워크 예외 처리 등은 구현 전에 검증한다.

###### 6.2 관측 지표 추가

기존 `samples.csv`, `simulation_ticks.csv`, `mover_rollbacks.csv`, `diagnostic_phases.csv`, `auto_events.csv`를 유지하고, 신규 보정 로그(예: `correction_events.csv`, `correction_samples.csv`)에 다음을 추가한다.

| 항목 | 목적 |
|---|---|
| correction episode ID 및 event serial | 중복 보정과 연속 롤백 분리 |
| local/server frame, Offset, rollback serial | 시간축 변화 대응 |
| base visual 전후 위치, 최종 visual 위치 | 정상 스무딩과 추가 보정 효과 분리 |
| 측정한 C 또는 대리값 및 추정 종류 | 실제 보정 대상의 크기 검증 |
| E, G, 입력 벡터, 기준/실제 속도, 보정 속도 | 방향별 수렴 및 공간 괴리 |
| 요청/실제 수렴 시간, 누적 에피소드 시간 | 시간 제약 검증 |
| 클램프/충돌 검사/강제 정렬 사유 및 크기 | 실패 및 안전 정책 분석 |
| Mesh와 Camera의 월드 변환 | 카메라와 캐릭터 표현의 일관성 |

신규 계측은 서버/클라이언트 시뮬레이션 결과 자체의 변화 여부도 확인해야 한다. 동일 입력 시나리오에서 알고리즘 ON/OFF에 의해 의도적으로 시뮬레이션 상태가 변경되지 않아야 한다. 단, 독립 실행의 네트워크/스케줄 비결정성 때문에 모든 좌표가 비트 단위로 동일할 것을 요구하지 않는다.

##### 7. 실험군 및 평가 설계

| 실험군 | 기본 스무딩 | Camera | 추가 정책 |
|---|---|---|---|
| M0 (기존) | OFF | Capsule | 없음 |
| M1 (기존) | ON | Capsule | 없음 |
| M2 (주 기준선) | ON | 시각 위치 | 없음 |
| M2-F (추가 대조군) | ON | 시각 위치 | 고정 시간 보정 |
| M3 | ON | 시각 위치 | 거리 기반 적응형 수렴 |
| M4 | ON | 시각 위치 | 거리 + 입력 방향 + 속도 연속성 |
| M5 | ON | 시각 위치 | M4 + 공간/시간/충돌 제약 |

M0~M2는 기존 연구에서 사용한 그룹 번호를 유지한다. M2-F는 적응형 정책의 효과를 고정 시간 보정과 분리하기 위해 이 문서에서 추가 제안한 대조군이다. 각 신규 그룹의 효과를 동일 Mover Pawn, 설정, 카메라 조건의 M2와 비교한다. M3/M4/M5의 기능별 기여는 단계별 비교로 확인한다.

###### 7.1 1차 평지 검증

기존 H/G의 6개 조건을 사용한다.

| 조건 | 방향 | 단절 |
|---|---:|---|
| N0_A000 | 0° | 정상 |
| N0_A180 | 180° | 정상 |
| TX0500_A000 | 0° | TX 0.5초 |
| TX0500_A180 | 180° | TX 0.5초 |
| BOTH0500_A180 | 180° | 양방향 0.5초 |
| TX1200_A180 | 180° | TX 1.2초 |

우선 M2/M2-F/M3/M4를 각 조건 5회씩 반복(6×4×5=120회)하는 계획을 제안한다. 단계적으로 구현하여 작은 파일럿을 통과한 그룹만 전체 반복 실험에 투입한다. M5는 장애물 테스트가 가능한 이후 단계에 포함한다. 알고리즘 추가 후의 성능 비교는 기존 M2 자료를 참고하되 동일 빌드에서 재측정한다.

###### 7.2 파라미터 탐색과 독립 검증

초기 탐색 범위의 예시(확정값이 아님):

| 파라미터 | 후보 |
|---|---|
| 고정 보정 시간 T (M2-F) | 0.15 / 0.30 / 0.45 / 0.60초 |
| 직진 기준 보정 속도 비율 | 10 / 20 / 40% |
| 최대 허용 수렴 시간 | 0.25 / 0.5 / 1.0초 |
| 최대 허용 수평 괴리 | 50 / 100 / 200cm |
| 측면 보정 및 보정 가속도 제한 | 초기 로그 분포에 따라 후보를 설정 |

모든 조합을 무차별로 실행하지 않는다. M2/M2-F/M3/M4 비교로 기능별 효과를 확인하고 대표 조건에서 파라미터를 탐색한다. 탐색에 사용한 trial과 최종 성능 검증용 trial을 분리한다. 45°/90°/135° 방향 전환, 0.25초/1초 장애, 지터/랜덤 손실, 250/750cm/s 속도 및 방향 전환 시점 변경을 독립 검증 조건으로 사용한다. 각 독립 조건 최소 5회는 초기 권장값이며 분산과 통계 검정력에 따라 조정한다.

가능하면 조건 및 비교군 순서를 균형화하고 실제 장애 설정 시각, 프레임률, 엔진 설정 및 seed(지원되는 경우)를 기록한다. PIE 단일 프로세스 이후 별도 데디케이티드 서버/클라이언트에서 재검증한다. 패킷 에뮬레이션 설정과 실제 도착 패턴은 구분한다.

###### 7.3 2차 공간 및 게임플레이 검증

M5는 평지부터 추가하고 이후 순서대로 장애물/좁은 통로, 90° 모서리, 점프·착지, 이동 기반 객체, Enemy 공격/피격 및 상호작용을 검증한다. 서버의 실제 판정 결과와 플레이어 화면의 표시 일치 여부를 함께 기록한다. 타격 판정은 프로젝트의 실제 공격/피격 구현에 맞춰 정의하며 모든 공격이 Capsule 기반이라고 가정하지 않는다.

##### 8. 평가 지표 및 성공 판단

###### 8.1 주요 성능 지표

| 평가 목적 | 지표 | 좋은 방향 |
|---|---|---|
| 화면 튐 | Mesh/Camera 최대 프레임 변위 및 상위 분위수 | 작음 |
| 입력 의도 | 정상 대조군을 제외한 역방향 이동 누적 거리, 입력 방향 속도 부족량 | 작음 |
| 측면 이탈 | 정상 대조군 대비 측면 이동 거리 | 작음 |
| 조작 연속성 | 100ms 속도 편차, 가속도 변화량, 입력 반전/정지 반응 지연 | 작음 |
| 공간 일관성 | G 최대값, G 시간 적분(cm·s), 허용치 초과 시간 | 작음 |
| 수렴 | 허용 오차 이내 유지까지 걸린 시간 및 미수렴 비율 | 작음 |
| 안전성 | 관통/Overlap, 강제 정렬, 제약 위반 및 표시/판정 불일치 빈도 | 작음 |
| 정상 동작 | N0 입력 반응 및 M2 대비 불필요한 보정 횟수 | 변화 없음에 가까움 |
| 시뮬레이션 | Capsule 상태, 입력, 서버 권위에 대한 의도적 변형 | 없음 |

역방향 이동량은 입력이 0이 아닌 구간에서 프레임 변위와 입력 단위 벡터의 내적의 음수 부분을 누적한다. 정상 방향 전환의 관성 영향을 동일 입력·동일 시간축 대조군에서 분리한다. 최대 속도 임계값 하나를 맞추는 방식은 평가 지표를 직접 최적화하는 문제가 있으므로 보조 지표로만 사용한다.

수렴 시간은 보정 이벤트 이후 G 또는 추가 E가 허용 오차 이내에서 일정 기간 유지될 때까지로 정의한다. 기본 스무딩이 만드는 정상 G를 고려하며 초기 허용 오차 및 유지 시간은 정상 데이터로 보정한다. 관측 종료 시 미수렴은 실패/중도절단으로 별도 표시한다. 같은 롤백 에피소드 중 여러 보정을 독립 표본으로 세지 않는다.

###### 8.2 결과 해석 기준

- M3가 M2-F보다 다양한 보정 크기에서 유리한지, M4가 M3보다 입력 의도 관련 지표에 유리한지, M5가 M4보다 공간 안전성에 유리한지 단계별 확인한다.
- 기본 스무딩 대비 개선율은 (기준값-제안값)/기준값으로 계산한다. 기준값이 0이면 절대 변화량으로 보고한다.
- 각 trial을 독립 분석 단위로 사용하고 조건별 중앙값, 분산/사분위수 및 불확실성을 보고한다. 프레임 수를 독립 반복 수로 취급하지 않는다.
- 하나의 종합 점수에 임의 가중치를 부여하여 개선을 주장하지 않는다. 부드러움, 반응성, 괴리 및 안전성의 trade-off/Pareto 관계를 제시한다.
- M2 대비 더 낮은 순간 변위 및 역방향 이동을 목표로 하되 정상 조작 반응의 저하, 오차 증가, 강제 정렬을 함께 평가한다. 사전 허용 한계는 파일럿 후 최종 검증 전에 정한다.

###### 8.3 사람의 체감 검증

자동 측정값은 체감의 대리지표이다. 이후 동일한 네트워크 시나리오에서 비교 영상과 직접 조작 평가를 수행한다. 가능하면 표시 순서를 무작위화하고 알고리즘 이름을 숨긴 비교로 튐, 방향 의도 불일치, 카메라 불편 및 전체 조작감을 평가한다. 주관적 개선율은 실제 결과가 있을 때만 보고한다.

##### 9. 개발 로드맵 및 완료 조건

| 단계 | 작업 | 다음 단계 진입 기준 |
|---|---|---|
| 0 | 기준선 재현 및 추가 시각 루트 검증 | 오프셋 0에서 M2 동등 동작, 서버/ Capsule 불변 |
| 1 | 보정 이벤트/표시 불연속 검출 및 계측 | 정상 틱 오탐 및 중복 재타깃팅 검증, 실제 C와 대리값 구분 |
| 2 | M2-F와 M3 구현 | 평지에서 수렴·재보정·정지 테스트 통과 |
| 3 | M4 입력 의도 및 가속도 제한 | 방향 반전과 연속 롤백의 효과를 M3와 비교 |
| 4 | M5 위치 괴리/시간 제한/환경 정책 | 공간적 불일치 및 예외 처리 측정 |
| 5 | 독립 조건·별도 프로세스·주관 평가 | 일반화 가능성과 trade-off 검증 |
| 6 | 최종 분석 및 연구 보고 | 개선뿐 아니라 실패 조건, 한계, 파라미터 선택 근거 제시 |

##### 10. 참고 및 미확정 사항

- 선행 실험 결과 및 M0~M2 설정: `14_Rubberband_ProblemDiscovery.md`, `13_MoverCorrectionDiagnostic.md`, 최신 진단 `Trials.zip`.
- B 연구 `러버밴딩 체감 완화 (B) 실험 정리.pdf`의 보정 거리/시간 상수 모델, 지터 적응형 보정, 속도 제한 실험 실패 사례 및 반응 지연 trade-off를 방법론으로 참고한다. B의 95~99% 감소율이나 Ada-T의 k=7.6을 본인 캐릭터에 그대로 적용하지 않는다.
- Mover 및 Network Prediction의 `VisualComponentOffset`, `FinalizeSmoothingFrame()`, `ShouldReconcile()` 및 Fixed Smoothing 관련 구현은 확보한 UE 5.8 엔진 소스와 기존 진단 결과를 참조한다. 실제 추가 컴포넌트의 적용 시점과 최종 transform은 런타임에서 확인해야 한다.
- IA-CS라는 이름, 수렴/방향/환경 정책, 비교군 M2-F, 탐색 파라미터와 반복 횟수는 후속 연구를 위해 제안한 설계이며 검증된 최적값이 아니다. 정확한 엔진 내부 재조정량의 전 이벤트 계측과 시각적 보정 분리도 아직 완료되지 않았다.
- 이번 문서 작성에서 새로운 C++ 구현, UE 빌드, 실험 실행 또는 성능 검증은 하지 않았다.

**최종 목표:** 기본 Mover의 정상 보간과 서버 권위를 유지하면서 큰 위치 보정이 발생했을 때 플레이어가 경험하는 순간 이동과 입력 불일치를 줄이고, 판정 위치와 표시 위치의 괴리를 관리하는 적응형 시각 보정 알고리즘을 검증한다.


---

## 별도 선행 연구 — B(체감 완화)

> 아래 문서는 원격 캐릭터 관찰 연구와 관련된 원본 기록이다. 로컬 Autonomous Proxy RAVS의 실측 결과와 혼합하지 않는다.

### `01_측정설정.md`

> 원본: `docs/Research/C_ObserverSmoothing/01_측정설정.md`

#### 01. B(체감 완화) 측정 설정

기준일: 2026-11-18 KST. 브랜치 `YHJ-rubberband-mitigation`. **이 문서는 B 담당이 먼저 정한 기본값이다.** A·C도 같은 조건표·기록 형식을 쓰면 결과를 한 표에 놓을 수 있으니, 다르게 가야 하면 이 문서를 고쳐서 맞춘다.

##### 1. 범위

- 대상: **Client A 화면에 보이는 Client B 캐릭터**(Simulated Proxy). 자기 캐릭터 교정(Autonomous Proxy)은 A(예방)와 겹치므로 B 4단계(선택)로 미룬다.
- 목표: 지연·지터·손실 때문에 생기는 위치 보정이 화면에서 덜 튀고 덜 끌려가 보이게 한다. **위치 오차 자체를 줄이는 것은 A의 몫이고, B는 남은 오차가 보이는 방식을 다룬다.** 대신 화면 위치와 서버 위치의 차이가 정해 둔 상한을 넘지 않아야 한다.

##### 2. 추가한 코드

| 파일 | 역할 |
|---|---|
| `Source/GE_AIReplication/Rubberband/RubberbandCharacter` | 템플릿 캐릭터 + 기록용 CMC + 자동 입력. BP 자식으로 사용 |
| `.../RubberbandMovementComponent` | 엔진 동작 그대로, Simulated Proxy 보정(`SmoothCorrection`)을 기록기에 알림. 2단계 적응형 스무딩도 여기에 넣는다 |
| `.../RubberbandInputScriptComponent` | Client B의 고정 입력 패턴 재생(`rb.Script.Start`) |
| `.../RubberbandRecordingSubsystem` | 월드마다 하나. 서버·클라 위치와 보정, 스무딩 설정, 실제 적용된 에뮬레이션 값을 CSV/JSON으로 기록. 스무딩 방식 전환 CVar 제공 |
| `Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py` | 조건별 지표 계산 |

공용 변경은 하나다. `AGE_AIReplicationCharacter` 생성자가 `FObjectInitializer`를 받도록 바꿨다(기본 인자라 기존 BP·코드 동작은 같다). 자식 클래스가 CMC 클래스를 바꾸려면 필요하다.

##### 3. 에디터 준비 (1회)

1. `BP_ThirdPersonCharacter`를 복제해 `BP_RubberbandCharacter`로 만들고, Class Settings → Parent Class를 `RubberbandCharacter`로 바꾼다.
2. 테스트 맵(평지, 예: `/Game/YHJ/Lv_Rubberband`)을 만들고 World Settings → GameMode Override에서 Default Pawn을 `BP_RubberbandCharacter`로 지정한다. PlayerStart는 서로 겹치지 않게 2개 이상 둔다.
3. 장애물은 처음에는 두지 않는다. 평지에서 러버밴딩이 나오는지부터 본다.

##### 4. 네트워크 조건

**지연은 Client A(보는 쪽)의 받는 쪽에만 건다.** B 캐릭터 움직임은 "Client B → 서버 → Client A" 경로로 보이는데, 지연을 한 곳에 두면 해석이 깔끔하다.

| 이름 | `PktIncomingLagMin` / `Max` (ms) | `PktIncomingLoss` (%) | 보는 것 |
|---|---|---|---|
| N0 | 0 / 0 | 0 | 기준 |
| L100 | 100 / 100 | 0 | 고정 지연 |
| L200 | 200 / 200 | 0 | 고정 지연 |
| L300 | 300 / 300 | 0 | 고정 지연 |
| J50-150 | 50 / 150 | 0 | 지터 |
| J100-300 | 100 / 300 | 0 | 지터 |
| L200-P3 | 200 / 200 | 3 | 손실 |

- Min ≠ Max이면 패킷마다 그 사이에서 지연이 정해진다. 그래서 평균 지연과 지터를 분리하려고 L과 J를 따로 둔다.
- 실제로 적용된 값은 각 프로세스의 `*_meta.json`의 `PacketSimulation`에 남는다. 측정 후 반드시 확인한다.

##### 5. 스무딩 조건 (1단계 기준선)

| 이름 | 설정 |
|---|---|
| Disabled | `rb.Smooth.Mode 0` (즉시 보정) |
| Linear | `rb.Smooth.Mode 1` |
| Exponential | `rb.Smooth.Mode 2` (프로젝트 기본. `AGE_AIReplicationCharacter::BeginPlay`가 0.06s로 바꿔 둠, 엔진 기본은 0.1s) |

`rb.Smooth.LocationTime <초>`로 스무딩 시간도 바꿀 수 있다(CMC가 캐시한 값까지 바꾼다. 기록되는 `SmoothLocationTime`은 실제 사용 값). 같은 BeginPlay에서 플레이어 NetUpdateFrequency도 60Hz(최소 30Hz)로 고정돼 있다. 보정 거리가 `NetworkNoSmoothUpdateDistance`(기본 384cm)를 넘으면 엔진이 스무딩 없이 순간 이동시킨다. 이는 `corrections.csv`의 `NoSmooth` 열로 기록된다.

##### 6. Client B 이동 패턴

Client B 창에서 `rb.Script.Start [반복 수]`(기본 5). 입력은 `AddMovementInput`으로 넣으므로 실제 플레이어 경로(클라 예측 → 서버 → 다른 클라)를 탄다. 방향은 월드 기준(Yaw 0 = +X).

| 순서 | 단계 | 방향(Yaw) | 시간(s) | 의도 |
|---|---|---|---|---|
| 1 | Forward | 0 | 2.0 | 가속 |
| 2 | Stop | 입력 없음 | 1.0 | 급정지 |
| 3 | TurnRight | 90 | 1.5 | 직각 전환 |
| 4 | Reverse | 270 | 1.5 | 180° 반전 |
| 5 | Stop | 입력 없음 | 0.5 | 급정지 |
| 6~11 | Zig/Zag ×3 | 45 / 315 | 0.4씩 | 빠른 좌우 전환 |
| 12 | JumpForward | 0 + 점프 | 1.2 | 공중 이동 |
| 13 | Stop | 입력 없음 | 1.0 | 착지 후 정지 |
| 14 | ReturnHome | 시작점 방향 | 최대 8.0 | 반경 60cm 도착 시 종료(위치가 누적해서 밀리지 않게) |
| 15 | Rest | 입력 없음 | 1.0 | 다음 반복 전 정지 |

한 바퀴 약 15~20초. 대시는 넣지 않았다. 속도를 클라에서만 바꾸면 서버와 어긋나 자기 캐릭터 교정(A 영역)이 생기기 때문이다. 필요하면 CMC 저장 이동 플래그로 따로 구현한다. 단계 경계는 `client_B_script.csv`에 남아서 분석 때 구간을 나눌 수 있다.

##### 7. 실행

###### 7.1 PIE (빠른 확인)

1. Play 설정: Net Mode = Play As Client, Number of Players = 2.
2. Editor Preferences → Level Editor → Play → Multiplayer Options → Network Emulation: 켜고, Emulation Target = Clients Only, Incoming 지연·손실을 조건표대로 둔다. PIE에서는 B에도 같은 받는 쪽 지연이 걸리지만, 서버가 받는 B의 이동은 그대로라 A가 보는 B 움직임 측정에는 영향이 없다.
3. 콘솔(`~`) 하나에서 다음을 입력한다. CVar는 프로세스 전체에 적용된다.
   `rb.RunId Exp01` → `rb.Condition L200` → `rb.Smooth.Mode 2` → `rb.Record 1`
4. Client B 창에서 `rb.Script.Start 5`. 끝나면 `rb.Record 0`.

###### 7.1-1 한 줄 실행: `rb.Run`

7.1의 3~4번을 한 번에 한다. **움직일 캐릭터(B)의 창**에서 입력한다.

```
rb.Run <Condition> [Loops=5] [SmoothMode] [SmoothTime] [RunId=자동]
예) rb.Run N0 1 2 0.06        // 기준선: Exponential 0.06s
    rb.Run L200 5 0           // 즉시 보정
    rb.Run J100-300 5 1 0.1   // Linear 0.1s
```

라벨·스무딩 CVar를 설정하고 `rb.Record 1` → 0.5초 뒤 스크립트 시작 → 마지막 반복 1초 뒤 `rb.Record 0`. RunId를 생략하면 `월일-시분초_Dis|Lin|Exp`로 자동 생성되어 폴더가 겹치지 않는다. 스무딩 덮어쓰기는 캐릭터에 남으므로 **실험에서는 SmoothMode·SmoothTime을 항상 적는다**(-1은 "직전 값 유지"라 재현이 안 된다). 네트워크 에뮬레이션은 명령으로 바뀌지 않으니 조건을 바꿀 때 PIE 설정(또는 실행 인자)을 먼저 바꾼다.

###### 7.1-2 전체 일괄 실행: `rb.Batch` (권장)

조건 × 스무딩 방식을 한 번에 돈다. PIE(Play As Client, 2인, 단일 프로세스)에서 **움직일 캐릭터(B)의 창**에 입력한다. 에디터의 네트워크 에뮬레이션은 꺼 둔다(배치가 직접 건다).

```
rb.Batch [Loops=3] [Conditions=N0,L100,L200,L300,J50-150,J100-300,L200-P3] [Modes=0,1,2] [SmoothTime=0.06]
예) rb.Batch                         // 7조건 x 3방식 = 21판, 약 20분
    rb.Batch 3 N0,L200,J100-300      // 9판
    rb.Batch.Stop                    // 취소(에뮬레이션도 0으로 되돌림)
```

판마다: 다른 클라 월드(A)의 NetDriver에 받는 쪽 지연·손실 적용 → 1.5초 대기 → 기록 시작 → 0.5초 뒤 스크립트 → 끝나고 1초 뒤 기록 종료 → 2초 대기 → 다음 판. 폴더는 `B<월일-시분>_<Dis|Lin|Exp>/<조건>/`. 조건 이름 규칙: `N0`, `L<ms>`, `J<최소>-<최대>`, 끝에 `-P<손실%>`. 끝나면 로그에 분석 명령이 찍힌다:

```
python Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py Saved/Experiments/Rubberband --batch B1123-2230
```

`report.md`에 조건 × 방식 표(튐/분, 수렴 시간, 화면-서버 차이, 추정 지연, 순간이동)가 나온다. 움직이지 않은 캐릭터(A)는 자동으로 제외된다.

###### 7.2 별도 프로세스 (정식 측정)

같은 PC에서 서버 1 + 클라 2를 띄운다. (`$UE` = UnrealEditor.exe, `$P` = .uproject, 맵 경로는 실제 맵으로)

```powershell
& $UE $P /Game/YHJ/Lv_Rubberband -server -game -log -port=7777 `
  -ExecCmds="rb.RunId Exp01, rb.Condition L200, rb.Record 1"
& $UE $P 127.0.0.1:7777 -game -log -windowed -ResX=960 -ResY=540 -SharpClientId=A `
  -PktIncomingLagMin=200 -PktIncomingLagMax=200 -PktIncomingLoss=0 `
  -ExecCmds="rb.RunId Exp01, rb.Condition L200, rb.Smooth.Mode 2, rb.Record 1"
& $UE $P 127.0.0.1:7777 -game -log -windowed -ResX=960 -ResY=540 -SharpClientId=B `
  -ExecCmds="rb.RunId Exp01, rb.Condition L200, rb.Record 1"
```

B 창에서 `rb.Script.Start 5` → 끝나면 세 창 모두 `rb.Record 0` 또는 종료(종료 시 자동으로 마감 기록).

###### 7.3 규칙

- **CVar는 에디터를 끌 때까지 남는다.** PIE를 다시 켜면 `rb.Record 1`이 그대로라 시작하자마자 기록을 시도한다. PIE마다 `rb.RunId`를 새로 정하거나, 끝낼 때 `rb.Record 0`을 친다.
- **RunId·Condition 조합은 한 번만 쓴다.** 같은 폴더에 같은 파일이 있으면 기록기가 섞지 않고 멈춘다(로그 `Recording already exists`). 스무딩 방식별로 RunId를 나눈다(예: `Dis01`, `Lin01`, `Exp01`).
- 서버·클라는 반드시 같은 PC에서 돌린다. `HostTime`(`FPlatformTime::Seconds`)이 프로세스 간에 같은 시계라서 정렬에 쓴다.
- Listen Server 호스트 화면은 원격 캐릭터 스무딩 설정이 다르므로(`ListenServerNetworkSimulatedSmooth*`) 보는 쪽(A)으로 쓰지 않는다.

##### 8. 기록 파일

`Saved/Experiments/Rubberband/<RunId>/<Condition>/` (Git 제외. README가 먼저 생성됨)

| 파일 | 내용 |
|---|---|
| `server_samples.csv` | 서버의 모든 플레이어 캐릭터 위치·속도 (`PlayerId`로 구분) |
| `client_<Id>_samples.csv` | 그 클라 화면의 캐릭터: `Capsule*`(캡슐), `Visual*`(메시 기준 화면 위치), 스무딩 방식·시간, 누적 보정 수·마지막 보정 거리. `NetRole`=Simulated가 남의 캐릭터 |
| `client_<Id>_corrections.csv` | 받은 보정마다: 보정 전·후 위치, 거리, 속도, 서버 상태 시각, 스무딩 설정, `NoSmooth` |
| `client_B_script.csv` | 자동 입력 단계 시작·종료 시각 (PIE에서는 클라 ID가 `PIE<n>`) |
| `*_meta.json` | 역할, 실제 적용된 패킷 시뮬레이션 값, 스무딩 덮어쓰기 값, 종료 사유(`Outcome`) |

공통 열: `RunId, Condition, Role, ClientId, PlayerId, NetRole, HostTime, ServerTime, Frame, FrameMs`. 기존 Recorder와 이름을 맞췄다(`ServerTime`은 클라에서는 추정 서버 시각).

##### 9. 분석

```powershell
python Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py Saved/Experiments/Rubberband/Exp01 Saved/Experiments/Rubberband/Dis01 ...
```

출력은 `Saved/Tasks/<시각>-rubberband-metrics-<id>/`(README 포함): `summary.csv`, `shift_curve.csv`, `report.md`.

| 지표 | 뜻 | B에서의 방향 |
|---|---|---|
| GapMean/P95/Max | 같은 시각의 화면 위치 − 서버 위치 | 상한 안에 있어야 함(반대 지표) |
| BestShiftSec, GapAfterShift | 지연만큼 당겨 비교했을 때의 추정 지연과 남는 차이 | 지연 항 분리용 |
| PopCount, PopPerMin | 한 프레임 화면 이동이 (지연 보정한) 서버 이동과 8cm 넘게 다른 횟수 = 튐 | ↓ |
| SpeedSpikes | 화면 속도가 750cm/s를 넘은 프레임(최대 500cm/s 캐릭터) | ↓ |
| AccelP95, JerkP95 | 화면 움직임의 부드러움 | ↓ |
| Corrections, CorrDist*, NoSmooth | 받은 보정의 수·크기·순간 이동 수 | 원인 설명용 |
| SettleMean/P95 | 보정 후 화면이 캡슐을 따라잡는 시간 = 끌려가는 시간 | 짧을수록 반응적, 너무 짧으면 튐 |

임계값은 `--pop-cm`, `--max-speed`, `--settle-cm`로 바꾼다.

##### 10. 1단계 측정 순서

1. 평지 + N0 + Exponential로 한 번 돌려 파일·지표가 정상인지 본다.
2. 조건 7개 × 스무딩 3개 = 21회(각 5바퀴, 약 1.5분)를 측정한다.
3. 기본 스무딩이 가장 부자연스러운 조건(튐/분, 수렴 시간, 순간 이동)을 찾아 B의 구체적 문제 정의로 쓴다. 같은 장면의 화면 녹화를 함께 남긴다.

##### 11. 검증 상태

- Python 분석 스크립트: 합성 데이터로 동작 확인(지연 0.1/0.2s 추정, 스무딩에 따른 튐 감소 확인).
- C++: **아직 빌드하지 않았다**(작성 환경에 UE 없음). 첫 빌드와 PIE 2인 실행으로 확인한 결과를 여기에 적는다.

##### 12. 1차 결과 (B1123-2226, PIE 단일 프로세스, 7조건 × 3방식 × 3바퀴)

- 에뮬레이션 적용 확인: 보는 클라(PIE1)만 지연, 추정 지연 N0 0 / L100 0.09 / L200 0.19 / L300 0.29 / J100-300 0.21s로 조건과 일치.
- **고정 지연(L100~L300, 손실 3%)**: 화면-서버 차이는 지연에 비례(35/71/108cm)하지만, 지연을 빼면 남는 차이는 약 3cm. 기본 Exponential(0.06s)에서 튐 거의 0(0~3회/분), 수렴 약 0.08s. **고정 지연은 '늦게 보임'(A 영역)이지 '튐'(B 영역)이 아니다.**
- **지터(J50-150, J100-300)**: Exponential에서도 튐 191 / 320회/분, 수렴 0.28 / 0.38s, 받은 보정 p95 27 / 35cm(고정 지연은 8cm). **기본 스무딩이 무너지는 곳은 지터다 → B의 문제 정의 후보.**
- Linear는 이 측정에서 즉시 보정과 같았다. 서버가 Exponential이라 이동 타임스탬프를 복제하지 않아(`ServerStateTime`=0) Linear 보간이 바로 끝났기 때문. `RubberbandCharacter`에서 `bNetworkAlwaysReplicateTransformUpdateTimestamp = true`로 고쳤고, Linear는 다시 측정한다.
- `PopPerMin`(8cm 기준)은 프레임당 이동량과 비슷해 잡음이 커서, 튐 지표는 `SpikePerMin`(화면 속도 > 750cm/s)을 쓴다.

### `02_적응형스무딩_설계.md`

> 원본: `docs/Research/C_ObserverSmoothing/02_적응형스무딩_설계.md`

#### 02. 적응형 스무딩 설계 (B 2단계)

기준일: 2026-11-23 KST. 입력 데이터: 1차 배치 `B1123-2226`([01 문서 12절](../C_ObserverSmoothing/01_측정설정.md#12-1차-결과-b1123-2226-pie-단일-프로세스-7조건--3방식--3바퀴)).

##### 1. 풀 문제

**지연이 들쭉날쭉한(지터) 네트워크에서, 언리얼 기본 Exponential 스무딩(0.06s)으로도 원격 캐릭터가 1분에 190~320번 튀고, 보정 후 0.28~0.38초 끌려간다.** 고정 지연(100~300ms)과 손실 3%에서는 같은 설정으로 튐이 0~3회/분이다. 즉 기본 스무딩은 "늦음"은 감추지만 "도착 간격의 흔들림"은 감추지 못한다.

##### 2. 원인 (측정으로 확인)

같은 배치의 Exponential 판, 보는 클라(A) 기준.

| 조건 | 도착 간격 p50 / p95 | 같은 프레임에 몰려 도착 | 80ms 넘게 끊긴 뒤 보정 크기 | 평소 보정 크기 | 튐 중 보정 직후 0.1s 이내 |
|---|---|---|---|---|---|
| L200 | 28 / 43ms | 0.1% | (11회) 0.5cm | 2.7cm | 100% (2회) |
| J50-150 | 27 / 84ms | 27% | (98회) 24.7cm | 10.2cm | 100% (169회) |
| J100-300 | 14 / 106ms | 44% | (187회) 31.4cm | 11.8cm | 100% (282회) |

흐름은 다음과 같다.

1. 지터가 있으면 업데이트가 **몰려 오고(한 프레임에 여러 개) 끊긴다(80~100ms 이상)**.
2. 끊긴 동안 클라는 원격 캐릭터를 마지막 속도로 **외삽**한다. 그사이 서버의 캐릭터가 멈추거나 방향을 바꾸면 외삽이 틀어진다.
3. 다음 업데이트가 오면 캡슐은 서버 위치로 바로 옮겨지고, 메시는 그 차이(25~31cm)를 0.06s 시간 상수로 따라잡는다. **0.06s에 30cm를 따라잡으면 화면 속도는 순간적으로 수백~1000cm/s 이상이 된다 → 튐.**
4. 고정 지연에서는 간격이 일정해 외삽 오차가 작고(3cm), 같은 0.06s 따라잡기로도 튀지 않는다.

따라서 B가 바꿀 것은 **보정을 화면에 펼치는 방식**이다. 서버·캡슐 위치(충돌·판정)는 건드리지 않는다. 메시 오프셋만 바꾸므로 A(예방)와 겹치지 않는다.

##### 3. 방법

엔진 Exponential 스무딩 위에 세 가지를 얹는다. 지터가 없으면 기본과 똑같이 동작하도록 만든다(고정 지연·N0에서 손해가 없어야 한다).

###### M1. 지터 추정기

- 보정을 받을 때마다 수신 시각 `R`(클라 시계)과 그 상태의 서버 시각 `S`(`GetReplicatedServerLastTransformUpdateTimeStamp`)를 쓴다.
- RTP(RFC 3550 6.4.1)의 도착 간격 지터를 그대로 쓴다.
  `D = (R_i − R_{i−1}) − (S_i − S_{i−1})`, `J ← J + (|D| − J) / 16`
  두 시계의 차이는 빼기에서 사라지므로 시계를 맞출 필요가 없다.
- 함께 기록: 직전 수신 이후 간격 `Gap`, 같은 프레임 묶음 수.
- 전제: 서버 시각이 복제되어야 한다. 1차 배치에서는 0이었고, `bNetworkAlwaysReplicateTransformUpdateTimestamp = true`로 고쳤다. 안 되면 `Gap`의 EWMA 편차로 대신한다.

###### M2. 지터 적응 스무딩 시간

- `T = clamp(T0 + k·J, T0, Tmax)`, 기본 `T0 = 0.06s`(현재 프로젝트 값), `k = 1.0`, `Tmax = 0.25s`.
- 지터가 0이면 T = T0이라 지금과 같다. 지터가 커지면 따라잡는 시간을 늘려 화면 속도를 낮춘다.
- 적용 위치: `SmoothCorrection`에서 `Super` 호출 전에 `ClientData->SmoothNetUpdateTime = T`.

###### M3. 보정 속도 제한

- 매 프레임 메시 오프셋이 줄어드는 양을 `Vc · dt`로 제한한다. 기본 `Vc = 300cm/s`. 즉 화면은 캡슐보다 최대 300cm/s 빠르게만 따라잡는다.
- 안전장치: 오프셋이 `Gmax`(기본 50cm)를 넘으면 제한을 풀어 Exponential 그대로 따라잡는다. 화면이 서버에서 너무 멀어지지 않게 한다.
- M2가 "얼마나 천천히"를 정하면, M3은 "아무리 커도 이 속도 이상은 아니다"를 보장한다.
- 적용 위치: `SmoothClientPosition_Interpolate` 뒤에서 오프셋 변화량을 자른다. 이 함수가 override 불가능하면 `SmoothClientPosition`을 override해서 앞뒤 오프셋을 비교한다.

###### M4. (시간 남으면) 적응형 보간 지연

외삽 대신, 받은 상태들을 서버 시각으로 버퍼에 쌓고 `현재 − D` 시점을 보간해서 그린다(Valve의 `cl_interp` 방식). `D`를 M1의 지터(예: `J`의 p95)에 맞춰 자동으로 정한다. 외삽 오차 자체가 없어지는 가장 근본적인 방법이지만 지연이 `D`만큼 늘고 구현량이 크다. M1~M3 결과를 보고 결정한다.

##### 4. 구현 계획

| 파일 | 변경 |
|---|---|
| `RubberbandMovementComponent` | `SmoothCorrection` override에 M1·M2 추가. `SmoothClientPosition(_Interpolate)` override로 M3 구현. 모드가 Adaptive가 아니면 지금과 동일 동작 |
| `RubberbandRecordingSubsystem` | `rb.Smooth.Mode 3` = Adaptive. CVar `rb.Ada.K`, `rb.Ada.MaxTime`, `rb.Ada.Vc`, `rb.Ada.Gmax`, `rb.Ada.UseTime`(M2 켬/끔), `rb.Ada.UseRate`(M3 켬/끔). 보정 CSV에 `Jitter, Gap, AppliedSmoothTime`, 샘플 CSV에 `Offset, RateLimited` 추가 |
| `RubberbandBatch.cpp` | 모드 3 이름 `Ada`. 고정값 비교용으로 SmoothTime을 판마다 바꿀 수 있게 `Modes`에 `2@0.15` 같은 표기 허용 |
| `rubberband_metrics.py` | 표 열에 Ada·고정 긴 스무딩 추가, `Jitter`·`RateLimited` 비율 요약 |

##### 5. 실험

| 이름 | 설정 | 왜 |
|---|---|---|
| Dis | 즉시 보정 | 하한 기준 |
| Exp | Exponential 0.06s | 현재 기준선 |
| Lin | Linear 0.06s (타임스탬프 고친 뒤 재측정) | 엔진 다른 모드 |
| Exp-0.15 / Exp-0.25 | 스무딩 시간만 고정으로 늘림 | **"그냥 길게 하면 되지 않나"에 대한 답.** 지터에선 좋아져도 고정 지연·N0에서 늘 늦어진다면 적응형의 이유가 된다 |
| Ada-T | M1+M2 | 시간 적응만의 효과 |
| Ada-R | M3만 | 속도 제한만의 효과 |
| Ada | M1+M2+M3 | 제안 방법 |

조건 7개 × 위 8개 × 3바퀴 = 56판, `rb.Batch` 약 55분. 같은 장면 비교 영상은 J100-300에서 Exp / Exp-0.25 / Ada 세 개를 녹화한다.

##### 6. 판정 기준

- **좋아져야 할 것 (지터 조건)**: `SpikePerMin` Exp 대비 50% 이상 감소, `JerkP95`·`SettleMean`도 함께 감소.
- **나빠지면 안 되는 것**
  - 지터 없는 조건(N0, L100~L300, L200-P3): 모든 지표가 Exp 대비 ±10% 안.
  - 모든 조건: `GapAfterShift`(지연 뺀 화면-서버 차이) 증가 5cm 이내, 화면-서버 차이 최대값 `Gmax` + 여유 이내.
- **주의(자기 채점 방지)**: 튐 지표는 "화면 속도 > 750cm/s"인데 M3은 화면 속도를 직접 제한한다. 그래서 튐 지표만으로 판정하지 않는다. Jerk, 수렴 시간, 화면-서버 차이, 영상을 함께 본다. `Vc`(300)는 지표 임계값에서 역산하지 않고 고정한다.

##### 7. 일정 (약 1주)

1. Linear 재측정 + 타임스탬프 복제 확인, `ServerStateTime`이 0이 아닌지 (0.5일)
2. M1 + 기록 열 추가 → 1판 돌려 지터 추정값이 조건별로 구분되는지 확인 (1일)
3. M2, M3 + CVar (1일)
4. 56판 배치, 분석, 파라미터 1회 조정 (1~2일)
5. 비교 영상, 결과 정리 (1일)

##### 8. 확인할 위험

- `SmoothClientPosition_Interpolate`의 virtual 여부, 오프셋 필드(`MeshTranslationOffset`) 접근 방식은 엔진 헤더로 먼저 확인한다.
- 패킷 순서가 뒤바뀌어 **오래된 상태가 나중에 오는지**: 타임스탬프 복제 후 `ServerStateTime`이 줄어드는 보정이 있는지 센다. 있으면 그런 보정은 무시하는 규칙을 M1에 넣는다(엔진이 이미 버리는지도 확인).
- 스무딩을 늘리면 화면이 서버보다 더 늦는다. 이 트레이드오프를 숨기지 않고 표로 보여 준다.
- 측정은 PIE 단일 프로세스다. 최종 수치 몇 개는 별도 프로세스(01 문서 7.2)로 재확인한다.

##### 9. 구현 상태 (2026-11-23)

###### 9.1 사전 확인 (배치 `B1123-2255`, Linear 재측정)

- 타임스탬프 복제 확인: `ServerStateTime` 0 없음(1417/1417), 줄어드는 값(순서 뒤바뀜) 0, 같은 값 3. 순서 뒤바뀜 처리 규칙은 지금은 필요 없다(같거나 작은 값은 지터 계산에서 건너뜀).
- M1 추정값(RFC 3550, 보정 CSV로 오프라인 계산): N0 4.6ms, L100~L300 5.5~5.8ms, L200-P3 6.0ms(손실 순간 최대 36ms), **J50-150 22.8ms, J100-300 30.0ms**. 지터 유무가 3~5배로 갈린다 → `JitterDeadZone = 10ms`.
- 기본값으로 계산한 스무딩 시간: 지터 없음 0.06s(기본과 동일), J50-150 약 0.14s, J100-300 약 0.18s.
- Linear(고친 뒤): 고정 지연에서 튐 0~6회/분으로 Exponential과 비슷하지만, 지터에서는 650~870회/분으로 Exponential(190~320)보다 나쁘다.

###### 9.2 코드

| 위치 | 내용 |
|---|---|
| `URubberbandMovementComponent::SmoothCorrection` | M1 지터 갱신(항상), Adaptive면 M2 스무딩 시간을 캐시(`SmoothNetUpdateTime`)에 설정, 보정 기록(지터·도착 간격 포함) |
| `URubberbandMovementComponent::SmoothClientPosition` | M3: 엔진 Exponential 갱신 뒤 오프셋 변화량을 `MaxCatchUpSpeed·dt`로 자르고 메시 다시 배치. 오프셋이 `RateLimitMaxOffset`을 넘으면 자르지 않음 |
| 파라미터(컴포넌트 UPROPERTY) | `JitterDeadZone 0.010`, `JitterGain 6`, `MaxSmoothTime 0.25`, `MaxCatchUpSpeed 300`, `RateLimitMaxOffset 50` |
| CVar | `rb.Smooth.Mode 3`(Adaptive), `rb.Ada.UseTime`, `rb.Ada.UseRate`, `rb.Ada.Gain/DeadZone/MaxTime/CatchUpSpeed/MaxOffset`(-1 = 컴포넌트 값 유지) |
| 기록 | 샘플 CSV `Variant, Jitter, RateLimited`, 보정 CSV `Variant, Jitter, ArrivalGap`, meta `Adaptive{...}` |
| `rb.Batch` 모드 표기 | `0` Dis, `1` Lin, `2` Exp, `3` Ada, `3t` Ada-T(M2만), `3r` Ada-R(M3만), `2@0.15` 고정 시간. 폴더 이름·Variant 열이 같은 이름을 쓴다 |
| 분석 | `Variant`별 열, Jerk p95·추정 지터·평균 스무딩 시간·속도 제한 비율 표 추가 |

###### 9.3 측정 명령 (42판, 약 45분)

```
rb.Batch 3 N0,L100,L200,L300,J50-150,J100-300,L200-P3 2,2@0.15,2@0.25,3t,3r,3
```

##### 10. 스윕 실험 (2026-11-27, 11/24 피드백 반영)

교수님 피드백: 문제를 숫자로 정의(어떤 조건부터 생기는지), 파라미터를 바꿔 가며 실험, 트레이드오프 관계와 최적점을 보이기.

###### 10.1 실험

| 그룹 | 가설 | 조건 × 방식 | 보는 지표 |
|---|---|---|---|
| J (문제 정의) | 평균 지연이 아니라 지연의 흔들림 폭이 튐을 만든다. 폭이 어느 값을 넘으면 기본 스무딩이 튀기 시작한다 | 평균 200ms 고정, 폭 0~300ms: `L200, J190-210, J175-225, J150-250, J125-275, J100-300, J50-350` × `Exp, Ada-T` | 튐/분 vs 폭, 큰 보정 직후 화면 최대 속도 p95 |
| T (트레이드오프) | 스무딩을 길게 고정하면 튐은 줄지만 반응이 늦어진다. Ada-T는 지터가 없으면 빠른 쪽, 있으면 부드러운 쪽에 선다 | `N0, J50-150, J100-300` × `Exp 0.06/0.10/0.15/0.25/0.40, Ada-T` | 멈춤 반응 지연 vs 튐/분, 수렴 시간 |
| A (튜닝) | Ada-T의 최대 스무딩 시간·기울기를 키우면 지터 튐이 고정 0.25s 수준까지 줄고, N0 반응은 그대로다 | `N0, J100-300` × `3t:m0.40, 3t:g12, 3t:m0.40:g12` (기본 3t는 T 그룹) | 같은 그래프 위의 점 |

반복: 그룹 J→T→A를 한 바퀴로 3번(반복 우선). 한 바퀴 38판, 약 38분 → 3바퀴 약 2시간. 중간에 멈춰도 끝난 바퀴는 그대로 쓴다.

###### 10.2 명령

```
rb.Plan 3            # 전체 (J,T,A) x 3회
rb.Plan 1 J          # 그룹 J만 1회 (약 14분)
rb.Batch.Stop        # 중단
```

움직이는 클라(B) 창에서 입력한다(`rb.Batch`와 같음). RunId는 `P<날짜-시각>_r<반복><그룹>_<방식>`이다.

###### 10.3 분석

```
python Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py Saved/Experiments/Rubberband --batch P1127-xxxx
python Tools/Analysis/C_ObserverSmoothing/rubberband_sweep_plot.py Saved/Tasks/<위 출력 폴더>
```

새 지표: `BigCorrPeakSpeedP95`(15cm 이상 보정 직후 0.1s 안 화면 최대 속도 p95), `BigCorrPopPct`(그중 750cm/s 초과 비율), `SpikeNearCorrPct`(튐 중 보정 직후 0.1s 안 비율). 그래프: `fig_jitter_sweep.png`, `fig_tradeoff.png`, `fig_mechanism.png`, 표: `sweep_report.md`.

###### 10.4 M3 정리 (기존 데이터)

M3 단독(Ada-R, 따라잡기 150cm/s)은 J100-300 튐 11/분으로 줄었지만, M3은 화면 속도를 직접 자르므로 튐 지표(속도 > 750)를 스스로 맞추는 구조다(6절 주의). M2와 함께 켠 Ada는 Ada-T와 차이가 없었다(J100-300 21.5 vs 22.7/분). 즉 M2가 이미 보정 직후 속도를 낮춰서 M3이 자를 구간이 거의 남지 않는다. 실제로 제한이 걸린 프레임은 Ada(M2+M3, 따라잡기 300cm/s)에서 0.1~0.3%, M3 단독(150cm/s)에서 J50-150 28%·J100-300 42%였다(두 판의 따라잡기 속도가 달라 엄밀한 비교는 아님) → 제안 방법에서 뺀다.

###### 10.5 결과 (배치 `P1127-1001`, 114판, 조건마다 3회)

분석 폴더: `Saved/Tasks/20261127-rubberband-P1127-1001` (`sweep_report.md`, `fig_*.png`). 프레임: 114판 중 9판에서 약 4,000프레임 중 1~3프레임만 50ms 초과(최대 201ms 1회). `r3J_Ada-T/J190-210`의 튐 13회/분은 그 판의 프레임 끊김(최대 106ms) 때문으로 보인다.

**지표 수정.** 멈춤 반응 지연을 다시 정의했다. 서버가 0.3s 이상 멈춘 경우만 멈춤으로 보고(방향 반전 제외), 화면이 0.15s 연속 20cm/s 미만일 때 멈춘 것으로 본다. 대기 상한은 3s다. 이전 정의는 화면이 한 프레임 잠깐 느려진 순간을 멈춤으로 잡아서, L200에서 183ms(네트워크 지연 200ms보다 짧음)가 나왔다. 새 정의에서는 263ms(= 200 + N0 반응 60)다. 이전 배치(`B1123`, `B1124`)의 멈춤 지연 수치는 이 정의로 다시 계산해야 비교할 수 있다.

**J (평균 200ms, 흔들림 폭만 변경)**

| 폭 ms | 0 | 20 | 50 | 100 | 150 | 200 | 300 |
|---|---|---|---|---|---|---|---|
| Exp 튐/분 | 3.0 | 2.3 | 35 | 147 | 244 | 327 | 404 |
| Ada-T 튐/분 | 1.1 | 4.5 | 4.9 | 4.9 | 17 | 18 | 55 |
| Exp 큰 보정 직후 속도 p95 | 646 | 714 | 774 | 920 | 1040 | 1110 | 1330 |
| Ada-T 같은 값 | 637 | (끊김) | 687 | 682 | 711 | 717 | 765 |
| Exp 멈춤 반응 ms | 263 | 261 | 273 | 295 | 302 | 329 | 369 |
| Ada-T 멈춤 반응 ms | 266 | 265 | 310 | 367 | 409 | 441 | 507 |

- 문제 경계: 같은 평균 지연에서 **폭 20ms까지는 튀지 않고, 50ms부터 튀기 시작해 폭에 거의 비례**한다.
- 원인: 큰 보정 직후 화면 속도가 폭에 따라 750을 넘는다. 큰 보정 중 튐으로 이어진 비율: Exp 0→44%, Ada-T 6% 이하.
- 비용: Ada-T는 지터가 클수록 멈춤 반응이 늦어진다(폭 200에서 +112ms). 지연을 뺀 화면-서버 차이는 같다(7.4 vs 7.8cm).

**T (트레이드오프)**

| 조건 | 지표 | Exp 0.06 | 0.10 | 0.15 | 0.25 | 0.40 | Ada-T |
|---|---|---|---|---|---|---|---|
| N0 | 멈춤 반응 ms | 60 | 94 | 123 | 162 | 162 | **61** |
| N0 | 수렴 s | 0.09 | 0.29 | 0.48 | 0.74 | 0.76 | **0.10** |
| J50-150 | 튐/분 / 반응 ms | 163 / 188 | 25 / 227 | 3.0 / 271 | 1.1 / 335 | 1.1 / 317 | 6.4 / 266 |
| J100-300 | 튐/분 / 반응 ms | 327 / 329 | 133 / 379 | 37 / 411 | 2.3 / 487 | 1.1 / 540 | 18 / 441 |

- 지터 조건에서 Ada-T는 고정값 곡선 **위의 한 점**이다(곡선보다 좋은 점은 아니다). 장점은 네트워크 상태에 따라 점을 스스로 옮긴다는 것이다. 지터가 없으면 0.06 자리(반응 61ms), 지터가 있으면 0.15~0.18 자리로 간다. 고정 0.25는 지터에서는 Ada-T보다 부드럽지만, N0에서도 항상 반응 162ms, 수렴 0.74s를 낸다.

**A (튜닝, J100-300)**

| 판 | 평균 스무딩 s | 튐/분 | 반응 ms | N0 반응 ms |
|---|---|---|---|---|
| Ada-T (g6, max0.25) | 0.18 | 18 | 441 | 61 |
| max0.40 | 0.17 | 19 | 430 | 55 |
| g12 | 0.25 | 1.9 | 486 | 56 |
| max0.40 + g12 | 0.30 | 1.9 | 487 | 55 |

- 지터 튐을 남긴 원인은 상한(max)이 아니라 **기울기(gain)**였다. 기본 Ada-T는 J100-300에서 0.18s로, 상한 0.25에 닿지 않았다. 앞서 "폭 300에서 상한에 걸린다"고 본 추정은 틀렸다(J50-350에서도 평균 0.20s).
- g12면 지터에서는 고정 0.25와 같은 점(튐 1.9~2.3, 반응 약 487ms)에 서고, N0에서는 기본과 같다(56ms). 비용은 지터 조건에서 Ada-T(g6)보다 반응이 45ms 늦어지는 것이다. 어느 쪽을 기본값으로 할지는 "튐 vs 반응" 중 무엇을 우선하느냐의 선택이다.

##### 11. 최종 발표 준비 (2026-11-27 오후)

###### 11.1 튐 모델과 관계식 (`Tools/Analysis/C_ObserverSmoothing/rubberband_relation.py`, 결과 `Saved/Tasks/20261127-rubberband-relation`)

모델: 보정 크기 D를 시간 상수 τ로 메우면 보정 직후 화면 속도는 대략 v + D/τ다. 튐 기준은 1.5·v_max = 750이므로 **D/τ > v_max/2 = 250cm/s이면 튄다.** 따라서 튀지 않으려면 τ ≥ D/250이어야 한다.

- 보정 12.2만 건(같은 프레임에 온 보정은 합침). D/τ 구간별 실제 튐 확률은 1.6%(0~50) → 17%(200~250) → 50%(400~500) → 63%(700~)로 단조 증가한다.
- 벡터 모델 |v + D벡터/τ|: 예측 속도가 1000을 넘으면 86~97%가 튀고, 600 미만은 2~4%만 튄다. **실제 튐 프레임의 83%는 직전 0.1s 안에 예측 속도 > 750인 보정이 있었다.** 예측 정밀도는 63%다.
- 보정 크기 p95 ≈ 300cm/s × 도착 간격 p95(지터 조건). 즉 D ≈ 0.6·v_max·g이고, τ ≥ 2·0.6·g ≈ 1.2·g다.
- 필요 τ와 추정 지터 J: τ = 0.06 + k·max(0, J − 10ms)에 맞추면 **보정 95%를 막는 k ≈ 4.8, 99%를 막는 k ≈ 7.6**이다. 실험한 k=6(튐 18/분)은 그 사이, k=12(1.9/분)는 99% 선 위다. 지터가 10ms 미만이면 필요 τ(0.03~0.05)가 기본 0.06보다 작다 → 데드존과 기본값 유지가 데이터로 정당화된다.
- J50-350에서는 필요 τ99 = 0.27이 상한 0.25보다 크다 → k만 키우면 상한이 걸린다(K 그룹에서 m0.30으로 확인).

###### 11.2 튐 기준 민감도 (`rubberband_sensitivity.py`, 결과 `Saved/Tasks/20261127-rubberband-sensitivity`)

| 기준 | N0 Exp 튐/분 | J100-300 Exp → Ada-T | 50ms 폭(J175-225) Exp |
|---|---|---|---|
| 600 | 89 (잡음) | 938 → 497 (−47%) | 523 |
| 750 | 0.8 | 327 → 18 (−94%) | 35 |
| 900 | 0.8 | 107 → 0.8 (−99%) | 1.1 |

- 600은 걷기 속도(500)에 너무 가까워 지터 없이도 잡음이 크다 → 기준으로 쓸 수 없다.
- 750과 900에서 결론(폭 100ms 이상 Ada-T가 86~99% 감소)은 같다.
- **튐이 시작되는 폭의 경계는 기준에 따라 50ms(750)~100ms(900)로 움직인다.** 발표에서는 "50~100ms"로 말한다.

###### 11.3 M4 보간 버퍼 (구현, 측정 전)

- `URubberbandMovementComponent`: 받은 상태를 서버 시각과 함께 버퍼(최대 64개)에 쌓고, `현재 − 시계 차이 − D` 시점을 보간해서 메시를 그린다. 버퍼가 비면 마지막 구간을 최대 0.1s 이어 그린 뒤 멈춘다. 순간이동 거리를 넘으면 버퍼를 비운다. 캡슐은 바꾸지 않는다.
- 시계 차이: 도착 시각 − 서버 시각의 최솟값(가장 빠른 도착)을 쓰고, 시계 차이가 벌어지는 것에 대비해 천천히 올린다.
- 고정 D(`4@0.05/0.10/0.15`)와 적응형 D = 0.03 + 4·J(`4a`, 상한 0.30)를 둔다. 4는 "간격 p95 ≈ 0.02 + 3.9·J"(11.1 데이터)에서 정했다.
- 기록: Variant `Buf-0.10`, `Buf-A`. `SmoothLocationTime` 열에는 버퍼 지연을 기록한다. 관계식 분석에서는 제외한다(τ가 없음).

###### 11.4 새 실험

| 명령 | 내용 | 판 수 / 시간 |
|---|---|---|
| `rb.Plan 3 B,K` | B: N0, J50-150, J100-300 × Exp, Ada-T g12, Buf 0.05/0.10/0.15, Buf-A. K: N0, J150-250, J100-300, J50-350 × Ada-T g7.6(식에서 유도), g7.6+max0.30 | 한 바퀴 26판, 3회 약 80분 |
| `Scripts/Experiments/C_ObserverSmoothing/RunRubberbandProcess.ps1` | 별도 프로세스(데디케이티드 서버 + A + B). 기본: N0, J50-150, J100-300 × 2, 3t, 3t:g12, 4a × 2회 | 24판, 판당 약 2분(기동 포함) |

K의 판정: 식에서 유도한 k=7.6이 보정 99%를 막는다면, 큰 보정 중 튐 비율(BigCorrPopPct)이 1% 근처이고 N0 반응은 기본(약 60ms)과 같아야 한다.

별도 프로세스 자동 진행: `rb.AutoScript <반복>`(B: 2명 이상 + 기록 3초 뒤 스크립트 시작), `rb.AutoQuit 1`(B는 스크립트가 끝나면 종료, 서버·A는 상대가 나가면 마감 후 종료, A는 서버가 끊겨도 종료).

###### 11.5 별도 프로세스 시험 판에서 찾은 문제 (S1127-1753, J100-300 × Exp, 1판)

- 자동 진행 정상: 세 프로세스가 스스로 시작·종료(B `ScriptDone`, 서버·A `PeerLeft`), A meta의 에뮬레이션 100-300ms 확인. 튐 283/분, 멈춤 반응 327ms로 PIE(327/분, 329ms)와 비슷하다.
- **서버 시각 스탬프는 움직이는 클라의 이동 시간**(`ServerLastTransformUpdateTimeStamp`)이라 서 있는 동안 멈춘다. 54초 대기 뒤 첫 갱신에서 D = 54s가 들어가 지터 추정(1/16 이동 평균)이 3초 넘게 튀었다. 그 판의 |D| 중앙값은 36ms인데 평균 J는 0.12s가 됐다.
  - 수정: 도착 간격 > `JitterMaxGap`(0.5s)인 샘플은 지터 계산에서 뺀다. VoIP 지터 추정에서 무음 구간을 빼는 것과 같다.
  - M4도 같은 원인으로 시계 차이가 대기 시간만큼 벌어져, 버퍼보다 훨씬 앞을 그리게(정지) 된다. 시계 차이가 `JitterMaxGap` 넘게 벌어지면 다시 맞추고 버퍼를 비운다.
  - PIE 배치(`P1127-1001`)에도 판 사이 약 4초 정지가 있어 판 시작 직후 약 1~2초 동안 J가 잠깐 컸을 수 있다. 판 전체 지표에는 작은 영향.
- 환경 차이: 데디케이티드 서버에서 B 갱신 간격 중앙값은 51ms(약 20Hz), PIE는 27ms(약 37Hz)다. 기본 상태의 외삽 구간이 PIE보다 길다는 점을 비교할 때 감안한다.

###### 11.6 결과: M4 버퍼, 유도한 기울기, 별도 프로세스 (2026-11-27 저녁)

PIE `P1127-1803`(지터 수정 빌드, 78판, 조건마다 3회). `P1127-1610`은 수정 전 빌드라 쓰지 않는다. 분석: `Saved/Tasks/20261127-rubberband-P1127-1803`.

| J100-300 | 튐/분 | 멈춤 반응 ms | 큰 보정 중 튐 % | 지연 뺀 화면-서버 차이 cm | N0 반응 ms |
|---|---|---|---|---|---|
| Exp 0.06 | 324 | 330 | 39 | 7.7 | 57 |
| Ada-T g12 | 3.0 | 479 | 0.7 | 7.2 | 57 |
| Ada-T g7.6 (식에서 유도) | 8.0 | 474 | 2.0 | 7.2 | 61 |
| Ada-T g7.6 + max0.30 | 7.6 | 441 | 0.8 | 7.0 | 60 |
| Buf 0.05 / 0.10 / 0.15 | 201 / 44 / 13 | 307 / 339 / 403 | 40 / 12 / 4.5 | 5.6 / 4.9 / 5.5 | 120 / 165 / 198 |
| Buf-A (0.03 + 4J) | 129 | 397 | 32 | 6.0 | 125 |

- **K 판정(유도한 기울기 7.6):** 모델은 큰 보정의 약 1%만 튐 경계를 넘는다고 예측했다. 실측 큰 보정 중 튐은 J150-250 0.7%, J100-300 2.0%, J50-350 3.5%이고, 상한을 0.30으로 올리면 0.5 / 0.8 / 2.5%다. N0 반응은 기본과 같다(61ms). → 식에서 나온 값이 실측과 대체로 맞는다. 지터가 가장 큰 조건에서는 상한이 걸려 예측보다 약간 나쁘다.
- **M4 버퍼:** 외삽을 하지 않아 경로가 정확하다(지연 뺀 차이 4.9~5.6cm vs Ada-T 7.2cm). 같은 반응 지연에서 고정 스무딩보다 덜 튄다(J100-300 Buf 0.15: 13회/403ms vs Exp 0.15: 37회/411ms, P1127-1001). 대신 **지터가 없어도 항상 지연을 더한다**(N0 반응 120~198ms vs Ada-T 57~61ms).
- **Buf-A가 고정 버퍼보다 나쁘다:** 평균 지연이 비슷한데(J50-150: Buf-A 0.118s, 36.7회 vs Buf 0.10s, 9.8회) 훨씬 많이 튄다. 지연 D를 판 중간에 계속 바꾸면 재생 시점이 당겨지거나 밀려서 화면 속도가 변한다(dD/dt만큼). VoIP의 적응형 재생 지연은 이 문제 때문에 말이 끊긴 구간(무음)에서만 지연을 바꾼다. 다음 후보: 지연 변화 속도를 제한하거나, 멈춰 있을 때만 바꾸기.

별도 프로세스 `S1127-1917`(데디케이티드 서버 + A + B, 24판, 조건마다 2회). 분석: `Saved/Tasks/20261127-rubberband-S1127-1917`.

| 조건 | Exp 튐/분 | Ada-T | Ada-T g12 | Buf-A | 반응 ms Exp / Ada-T / g12 |
|---|---|---|---|---|---|
| N0 | 48 ± 55 (87, 8.7) | 1.1 | 3.3 | 27 | 102 / 95 / 96 |
| J50-150 | 284 | 15 (−95%) | 3.8 (−99%) | 134 | 214 / 311 / 340 |
| J100-300 | 488 | 22 (−95%) | 12 (−97%) | 213 | 351 / 548 / 510 |

- 결론은 PIE와 같다. 지터에서 Ada-T가 95~99% 줄이고, 버퍼(적응형)는 효과가 작다.
- 별도 프로세스는 서버 갱신이 약 20Hz(PIE 약 37Hz)라 N0에서도 보정 p95가 10~13cm(PIE 7cm)이고, 0.06s에서 D/τ가 튐 경계(250)에 걸린다. 그래서 N0 Exp가 판마다 크게 다르다(87회, 8.7회). 87회 판은 전체 첫 판이고 보정이 유난히 컸다(p99 18cm). 첫 실행 준비 지연 영향으로 보이며, 다음 측정부터는 버리는 첫 판(워밍업)을 하나 둔다.
- 반응 비용은 PIE보다 크다(J100-300 Ada-T +197ms). 갱신 간격이 길어 추정 지터와 스무딩 시간이 더 크기 때문이다(평균 τ 0.22 vs PIE 0.18).
