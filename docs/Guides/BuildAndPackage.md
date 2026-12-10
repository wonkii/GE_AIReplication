# 빌드 및 패키징

1. 기존 v3.1을 별도 보존한다. v3.2는 Source 파일 이동 및 제거가 있으므로 기존 폴더에 덮어쓰지 말고 새 폴더에 압축을 푼다.
2. UE 5.8 플러그인과 Visual Studio C++ toolchain 설치를 확인한다. 기존 Binaries/Intermediate는 가져오지 않는다.
3. uproject에서 프로젝트 파일 재생성 후 `GE_AIReplicationEditor Win64 Development` 클린 빌드. UHT 오류 및 include 오류가 없는지 확인한다.
4. Blueprint Compile, A/B/C 개별 실험 및 ABC 데모를 순서대로 실행한다. PIE 종료/재실행 시 설정 복원 및 결과 CSV를 확인한다.
5. Windows PowerShell의 각 `-DryRun` 진입점을 확인한다. 패키징이 필요하면 [PackageLan.ps1](../../Scripts/Build/PackageLan.ps1)의 인자를 확인하고 실행한다. 기존 8개 명시적 Cook 맵과 Core Redirects 289개를 유지한다. Asset Manager의 Map 검색 루트는 Gameplay/Research/Templates로 갱신했으므로 실제 패키징 정책은 별도 확인한다.

AMR 및 ABC는 여전히 에디터 전용 데모 경로를 사용한다. Cook 대상에 맵이 들어가는 것과 패키지에서 AMR/ABC 기능이 동작하는 것은 다르다. UE/Windows 실기 검증은 본 배포에서 수행하지 못했다.
