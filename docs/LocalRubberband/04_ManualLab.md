# 4단계 — 직접 조작 러버밴딩 관찰 레벨 (CMC Baseline)

## 목적과 범위
직접 움직이는 자신의 캐릭터(Autonomous Proxy)에서 보정이 발생할 때 후퇴, 튐, 카메라 변화 및 조작감을 확인한다. 기존 자동 반복 실험과 분리한다. 서버 권위, CMC 예측·보정·입력 재실행은 그대로 유지한다. 이번 단계에는 Mover 이식이나 완화 알고리즘은 없다.

- 새 레벨: `/Game/SCB/LocalRubberband/Lv_LocalRubberbandManual` (에디터에서 생성)
- 템플릿: 첨부 프로젝트의 `/Game/SCB/LocalRubberband/Lv_LocalRubberband`. 기존 지형·PlayerStart 및 GameMode를 재사용하고 Enemy는 추가하지 않는다.
- 기존 `BP_LocalRubberbandGameMode` → `BP_LocalRubberbandCharacter_Clean` 재사용. BP를 재부모화하지 않는다. 수동 입력을 막거나 자동으로 입력 스크립트를 시작하지 않는다.
- 수동 기록: `Saved/Experiments/LocalRubberbandManual/` (기존 `LocalRubberband` 자동 분석과 분리).
- 수동 실험 코드는 에디터의 네트워크 테스트 지원 빌드 및 새 레벨의 PIE 클라이언트에서만 활성화한다. 전역 `Config`, `.uproject`, 기존 맵/BP 및 `lrb.Run/Batch`는 변경하지 않는다.

## 1. 설치 및 레벨 생성 (UE 5.8)
1. 에디터를 종료한다. 전체 수정본은 새 폴더에 풀고, 패치만 사용하는 경우 기존 `GE_AIReplication.uproject`가 있는 루트에 덮어쓴다(작업 트리 백업 권장). 기존 요구 플러그인과 SDK는 유지한다.
2. `GE_AIReplicationEditor` / Development Editor를 빌드하고 에디터를 실행한다. Hot Reload만으로 대체하지 않는다.
3. Save All, PIE 종료. File > Execute Python Script로 `Scripts/LocalRubberband/SetupManualLevel.py`를 실행한다. 또는 Output Log의 Cmd 모드에서 프로젝트 경로에 맞춰 `py "C:/Project/Scripts/LocalRubberband/SetupManualLevel.py"`를 실행한다.
4. 새 맵이 열리면 World Settings > GameMode Override가 `BP_LocalRubberbandGameMode`, Default Pawn이 `BP_LocalRubberbandCharacter_Clean`인지 확인한다. 기존 맵과 PlayerStart, 바닥 및 장애물이 동일한지 확인한다. 재실행 시 기존 새 맵을 열 뿐 덮어쓰지 않는다.
5. 생성 실패 시 원본 맵을 열어 File > Save Current Level As에서 `Content/SCB/LocalRubberband/Lv_LocalRubberbandManual.umap`으로 저장한 후 새 맵의 GameMode만 확인/수정한다. 기존 BP나 원본 맵은 변경하지 않는다.

이 배포에는 UE에서 저장한 신규 `.umap` 바이너리가 포함되지 않는다. 위 생성 작업이 필요하다. 에디터 Python API는 UE 5.8 공식 `LevelEditorSubsystem.new_level_from_template`를 사용한다.

## 2. PIE 설정
- Number of Players = **1**, Net Mode = **Play As Client**, Run Under One Process = ON. 보이는 클라이언트 한 명과 숨겨진 Dedicated Server 한 대 구성이다. Listen Server/Standalone에서는 실험이 시작되지 않는다.
- Enable Network Emulation = OFF (수동 도구가 클라이언트 설정을 직접 적용), Spawn Player At Default Player Start. 기존 FPS/Tick 설정 유지.
- Play 후 클라이언트 창을 클릭하고 스폰/PlayerState 동기화를 기다린다. WASD/마우스/Space가 작동하는지 확인한다. 기존 캐릭터 BP의 입력 매핑을 사용한다.
- 선택: 콘솔(`~`)에서 `p.NetShowCorrections 1` 및 `p.NetCorrectionLifetime 4`(해당 CVar가 존재하는 경우). 보정 디버그 시각화를 켠다. 종료 시 `p.NetShowCorrections 0`과 이전 lifetime 값으로 복구한다. 이는 엔진 전역 디버그 설정이므로 다른 PIE 창에도 표시될 수 있다.

## 3. 직접 체험
| 키 (키보드 상단 숫자) | 동작 |
|---|---|
| WASD / Mouse / Space | 기존 이동, 시점, 점프 |
| 6 | 정상 네트워크 N0 / Out 기록 시작 |
| 7 | 지상에서 클라이언트 위치만 이동 방향으로 최대 200cm 합성 오차 주입 |
| 8 | 선택한 방향 100% 패킷 손실을 1000ms 동안 적용 후 복원 |
| 9 | 기록 종료 및 원래 네트워크 설정 복원 |

키 7/8은 **6으로 기록을 시작한 뒤**, 한 세션에 둘 중 하나만 실행 가능하다. 각각 별도의 세션에서 비교한다. 7은 현재 수평 이동 방향(정지 시 캐릭터 전방), sweep으로 충돌을 검사하므로 실제 주입 거리는 더 작을 수 있다. 합성 오차 자체의 순간이동과 이후 서버 보정은 서로 다른 사건이며 보정은 보장되지 않는다. 키가 입력되지 않으면 아래 콘솔 명령을 사용한다. 게임 창 포커스와 BP 입력 매핑 충돌 여부를 확인한다.

### 추천 첫 실험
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

## 4. 기록과 해석
세션별 `manual_session.txt` (프로필/방향/PlayerId), `local_samples.csv`, `server_samples.csv`, `local_corrections.csv`, `local_replays.csv`, `local_script.csv`, `local_status.txt`, `server_status.txt` 생성. 기존 Recorder를 그대로 사용하므로 파일의 의미는 [1단계](README.md)와 같다. `ManualStart`, `ManualStop`, `SyntheticDesync`, `ManualInjectionRequestedCm`, `ManualBurstRequestedMs`, `BurstStart/End` 이벤트를 `local_script.csv`에 기록한다. 자동 입력 단계가 아닌 수동 이벤트 마커다.

- `Reason=Completed` 및 `WriterHealthy=1` 양쪽 확인. native correction callback과 replay 행이 나타났는지 확인. 빈 correction 로그는 실제 보정이 없었을 수 있다는 의미이지 실패 확정이 아니다.
- 보정 전후 영상을 함께 기록하고, 합성 오차 주입 프레임은 실제 보정의 튐으로 세지 않는다. `NetShiftCm`은 replay 그룹의 순 Capsule 이동이며 화면상 후퇴 거리와 다르다.
- 수동 입력 경로가 기록/고정되지 않으므로 통계적 비교의 독립 반복은 기존 자동 레벨에서 별도 수행한다. 현재 분석 스크립트는 `condition.txt` 자동 실행용이다. 수동 로그는 의도적으로 `manual_session.txt`를 사용하여 자동 집계에 섞이지 않도록 한다. 수동 전용 자동 분석은 아직 추가하지 않았다.

## 5. UE에서 확인해야 할 인수 테스트
- 새 맵 생성, 원본 맵/BP 보존, 1인 client PIE 스폰 및 수동 입력 확인.
- 6→9로 두 상태 파일 및 CSV 생성, `local_script.csv`에 자동 ScriptStart/StepEnter가 없는지 확인.
- 6→7→9에서 합성 마커 및 가능한 native 교정 확인. 6→8→9에서 BurstStart/End 및 복원 확인.
- 연속 손실 중 9, PIE 종료 후 재시작, 잘못된 맵/Standalone에서 명령 실행 거부 확인.
- 원래 자동 레벨의 `lrb.Run N0 In 1` 정상 동작 재검증.

빌드/PIE/화면 검증은 이 배포 제작 환경에서 수행할 수 없었다. 구현은 C++ 및 레벨 생성 스크립트 형태이며 실제 결과는 위 인수 테스트에서 확인한다. 후속 연구 방향은 [05_MoverMitigationPlan.md](05_MoverMitigationPlan.md)를 참조한다.

오프라인 검증: 기존 CSV/자동 실행 모의 테스트 10개와 신규 에디터 생성 모의 테스트 4개. 원본 자동화 테스트와 03 문서에 남아 있던 `Scripts/RunLocalRubberband.py` 참조를 실제 `Scripts/LocalRubberband/RunLocalRubberband.py`로 정정했다(자동 실행 로직은 미변경). 재실행: `python -m unittest discover -s Scripts/Analysis -p 'test_local_rubberband_*.py'`. 모의 테스트는 C++ 컴파일이나 에디터 실동작을 대체하지 않는다.
