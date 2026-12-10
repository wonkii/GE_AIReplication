# 아키텍처 개요

A는 조작자→서버의 이동 상태 전달, B는 서버→조작자 위치 보정 완화 및 누락 입력의 권위 이동 복구, C는 서버→관찰자 표시 스무딩을 담당한다. 개별 A/C는 CMC, B 핵심 AMR은 Mover다. ABC v2는 Mover Pawn에 A의 입력 상태와 C의 관찰자 표시 필터를 이식한 파일럿이다.

```text
OWNER (A: input+state, B: RAVS)
    | move / input history
    v
SERVER (B: AMR validation and movement)
    | authority state / diagnostic samples
    v
OBSERVER (C: adaptive visual smoothing)
```

C의 Mover 지터는 별도 진단 샘플로 추정한다. 서버의 충돌·권위 위치와 표시 위치를 구분한다. 기존 CMC A+C 공통 상속 및 개별 실험은 유지한다. v3/v3.1은 구조 및 Content 이전, v3.2는 모듈 공개 경계와 정리 작업이며 새로운 이동 정책이나 성능 결과가 없다.

[ABC 구현 명세](../Research/ABC_Integration/02_ABC_Mover_Pilot.md) · [의존 관계](DependencyMap.md) · [폴더 지도](DirectoryMap.md).
