# 문서 안내

- **팀 통합 최신 패치:** [A+B+C 공통 Mover 파일럿](Integration/02_ABC_Mover_Pilot.md) — `ABC.PlayDemo` 조작자/관찰자 2클라이언트, UE 빌드/PIE 미검증.
- **이전 통합 패치:** [A+C 공통 CMC 및 실험 격리](Integration/01_AC_Integration.md) — CMC 공통 기반, A+C 선택 비교, C 배치 복원, Cook 맵 보완. UE 5.8 빌드/PIE 미검증.
- **C 관찰자 체감 완화:** [측정 설정](B_체감완화/01_측정설정.md) · [적응형 스무딩 설계](B_체감완화/02_적응형스무딩_설계.md). 기존 폴더명 B는 과거 명칭이며 현재 발표의 C에 해당한다.

- **최신 중간 점검:** [Native/AMR 교차 실험 및 OBS 자동 녹화](LocalRubberband/08_AMR_Checkpoint_OBS.md) (252회 정량 / 84회 녹화, UE·OBS 실기 미검증).
- **이전 데모 후보:** [AMR v0.2.1 — 순차 차분 이동 복구 및 PlayDemo](LocalRubberband/07_AMR_PlayDemo.md) (UE 빌드/PIE 미검증, 시각 완화 기준선 유지). [AMR 108회 자동 비교](LocalRubberband/02_Experiment_Guide.md).

- **현행 로컬 러버밴딩:** [단일 TX Loss 완화 — 사양](LocalRubberband/05_TX_Recovery.md) · [실행 및 실험](LocalRubberband/02_Experiment_Guide.md) · [실측 결과](LocalRubberband/03_Experiment_Results.md) · [후속 계획](LocalRubberband/04_Research_Roadmap.md)
- **개발 이력:** [누적 개발 기록](LocalRubberband/01_Development_History.md) · [선행 연구](LocalRubberband/00_Pre_RAVS_Research.md) · [통합 정리 기록](LocalRubberband/06_Cleanup_Audit.md) · [옛 RAVS 가이드(보관)](Legacy/Ravs/README.md)
- **Lv_Jang 두 창 100 ms 탭 비교** · 소유자 창에서 세 전송 방식과 네 회선을 한 번에 실행하는 [관찰·측정 개발 명세](NetworkMovement/CMC_100ms_탭_두창_비교_실험명세.md)
- **네트워크 달리기 실험** · 같은 달리기 입력에서 별도 RPC와 이동 데이터 방식의 서버·소유자 위치 오차를 측정한다. [지터·손실 9조건 개발 명세](NetworkMovement/CMC_Baseline_컴포넌트비교_개발명세.md)

- **현재 첫 구현:** [Player 공격 → Enemy 긴 Root Motion 피격 → 벽 충돌 기준선](RootMotion_피격_벽충돌_기준선/README.md)
- **관절 분석 도구:** [관절 추출·PELT 개발 단계와 디버그 테스트](RootMotion_피격_벽충돌_기준선/08_관절추출_PELT_개발계획과테스트.md)
- **다음 Warp 구현:** [다구간 보정 구현 명세와 검증](RootMotion_피격_벽충돌_기준선/09_다구간_Warp_구현명세와검증.md)
- **다음 실험 도구 개발:** [YHJ 다중 벽·경사면 자동 순회 비교 계획](RootMotion_피격_벽충돌_기준선/11_다중벽_자동순회_개발계획.md) — 실제 6개 지점 조사, 모드별 자동 관찰 명령·카메라·배치 검증 명세
- **다중 벽 테스트 명령:** [자동 순회 실행 순서](RootMotion_피격_벽충돌_기준선/12_다중벽_순회_실행.md)
- **이전 문서와 변경 흐름:** [Legacy 계획 변경 요약](Legacy/계획_변경_요약.md)
- **계속 적용하는 팀 규칙:** [Saved 결과물 관리](Legacy/Workflow/Saved_결과물_관리.md)

기존 Architecture, M0~M8, Research, Reviews, Workflow와 프로젝트 개요·PR 통합 요약은 Legacy에 기존 하위 구조대로 보관한다.
