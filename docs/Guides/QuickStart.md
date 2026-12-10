# 빠른 시작

## 준비

- Windows, UE 5.8, 호환 Visual Studio C++/Windows SDK. 프로젝트 플러그인은 `GE_AIReplication.uproject` 참고.
- ZIP을 새로운 짧은 경로에 풀고, 프로젝트 파일을 재생성한다. `GE_AIReplicationEditor Win64 Development` 빌드를 성공시킨다.
- `BP_RubberbandCharacter`와 주요 연구 Blueprint의 Compile 상태를 확인한다. v3.2에서 Content 파일 바이트는 유지했지만 v3.1 이전의 참조 복구와 v3.2 소스 구조 변경에 대한 회귀 검증이 남아 있다.

## 통합 데모

PIE가 꺼진 에디터 Output Log에 `ABC.PlayDemo` 입력. 자동으로 비교 맵 및 Dedicated Server + Client 2 PIE를 설정하는 후보 구현이다. `[ABC] OWNER` / `[ABC] OBSERVER` 및 준비 로그를 확인한다. 창 번호를 가정하지 않는다.

| 창 | 키 |
|---|---|
| OWNER | WASD 이동, Shift 걷기/달리기, M B 전환, F/G TX 손실, R 랜덤, C/V 표시 |
| OBSERVER | J RX 지터, K Native/Fixed/Ada-T 전환, O 카메라 중심 |

정상망 이동 → Shift 확인 → J/K 비교 → F/G 손실 및 B 비교 순서로 확인한다. 정상 PIE 종료 후 `Saved/ABCIntegration/<GUID>/owner.csv`, `observer.csv` 확인.

- [ABC 상세 구현 및 주의사항](../Research/ABC_Integration/02_ABC_Mover_Pilot.md)
- [개별 실험 명령](ExperimentCommands.md)
- [빌드 및 검증 순서](BuildAndPackage.md)
