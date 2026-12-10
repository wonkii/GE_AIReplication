# 빌드 및 패키징

1. 기존 v2를 별도 보존한다. v3는 파일 이동이 많으므로 기존 폴더에 덮어쓰지 말고 새 폴더에 압축을 푼다.
2. UE 5.8 플러그인과 Visual Studio C++ toolchain 설치를 확인한다. 기존 Binaries/Intermediate는 가져오지 않는다.
3. uproject에서 프로젝트 파일 재생성 후 `GE_AIReplicationEditor Win64 Development` 클린 빌드. UHT 오류 및 include 오류가 없는지 확인한다.
4. Blueprint Compile, A/B/C 개별 실험 및 ABC 데모를 순서대로 실행한다. PIE 종료/재실행 시 설정 복원 및 결과 CSV를 확인한다.
5. Windows PowerShell의 각 `-DryRun` 진입점을 확인한다. 패키징이 필요하면 [PackageLan.ps1](../../Scripts/Build/PackageLan.ps1)의 인자를 확인하고 실행한다. 기존 Config 및 cook 대상은 v2 그대로다.

AMR 및 ABC는 여전히 에디터 전용 데모 경로를 사용한다. Cook 대상에 맵이 들어가는 것과 패키지에서 AMR/ABC 기능이 동작하는 것은 다르다. UE/Windows 실기 검증은 본 배포에서 수행하지 못했다.
