# AMR 중간 점검 v1 — Native 비교 및 OBS 자동 녹화

2026-12-07 · GE_AIReplication / UE 5.8 · **구현 후보: 엔진 독립 검증 통과, Windows UE 빌드/PIE/OBS 실제 캡처 미검증**.

## 1. 적용 범위와 기준선

- 기존 `AIReplication.zip`의 Source, Scripts, docs에 덮어쓰는 증분 패치. Content, Config, uproject, 맵, 기존 실험 결과 및 AMR 서버 복구 정책은 변경하지 않는다. 기존 프로젝트 백업 및 Editor/Live Coding 종료 후 적용하고 Development Editor / Win64 전체 빌드한다.
- 새로운 `Ravs.RunAmrCheckpoint`와 `Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py`를 사용한다. 기존 `Ravs.RunTxTests` 54회 및 `Ravs.RunAmrTests` 108회(OFF=기존 시각 완화)는 과거 실험의 재현을 위해 유지한다. 새로운 결과를 과거 108회와 동일 기준선으로 해석하지 않는다.
- **Checkpoint 및 PlayDemo의 AMR OFF = Native**: 자체 표시 손실 감지/외삽/복구 상태 머신을 우회하고 Display가 Mover native visual anchor에 그대로 종속되도록 유지. 카메라는 Capsule 중심을 추적. 서버 AMR 이력 RPC 및 차분 복구 비활성. AMR ON = 현재 v0.2.1의 Display 및 카메라 추적 + 서버 입력 이력 및 순차 차분 복구.
- Native는 비교용 Mover Pawn의 계측 기준선이다. 완전히 변경되지 않은 엔진 샘플 Pawn이라는 의미가 아니다. 양측 공통 native NP fixed 60Hz, input send count 18, remote input fault limit 2, time dilation OFF, 동일 이동 파라미터/시작 맵/카메라 프리셋. 공통 `FTxInputSequence` 진단 marker와 ACK, CSV, HUD는 유지한다. Marker는 이동 명령이나 보정 대상이 아니지만 전송 오버헤드는 있다. 입력 네트워크 비용의 순수 stock 비교가 목적이면 별도 실험이 필요하다.
- `Ravs.PlayDemo`의 M키도 Native/AMR 전환으로 변경했다. 복구 중 전환 불가. AMR로 되돌아올 때 원래 Display 카메라 중심 오프셋 복원. 수동 C/F/G/R/V 키 유지.

## 2. 실험 설계

| 손실 중 입력 | 이전 정지 | 이전 W 이동 | 방향 전환 수 |
|---|---|---|---:|
| 없음 | S01 | M01 | 0 |
| W | S02 | M02 | 0 |
| W → D | S03 | M03 | 1 |
| W → S | S04 | M04 | 1 |
| W → D → S | S05 | M05 | 2 |
| W → D → S → A | S06 | M06 | 3 |
| W → 입력 해제 | S07 | M07 | 0 |

W=월드 +X, D=+Y, S=-X, A=-Y. 실제 키보드 대신 Mover의 test intent를 넣는다. `t=0` 이전 약 1초 프리롤(정지), 0~2초 초기 상태, t=2초부터 TX 100% 손실(250ms 또는 1200ms), 정상망은 1.2초 sham. 실제 손실 시작 시각을 기준으로 입력 슬롯 균등 배분. 예: W/D/S는 1200ms에서 각 400ms, 250ms에서 각 약 83.3ms. 다중 방향 250ms는 압축된 스트레스 조건이며 실제 입력 로그에서 각 슬롯이 생성되었는지 검사한다. 손실 종료 뒤 마지막 입력을 t=4.5초까지 유지한 뒤 모든 입력 해제, t=18초까지 관측. 지연/지터/RX 손실/점프/벽 충돌은 이번 체크포인트 범위 아님. 지면 Static 필수.

정량 2 × 7 × 3 × 2 × 3 = 252회(126쌍), 예비 또는 녹화는 1회 반복 84회(42쌍). 각 시행 fresh PIE(전용 서버+클라이언트 1, 동일 프로세스). Worker 분할 단위는 pattern/repeat의 6개 케이스이며 정상/장애, OFF/ON이 동일 Worker에 할당된다. Native 먼저, AMR 다음. 동일 입력 계획 및 손실 지속 시간을 목표로 하나, 실행/패킷/실제 simulation frame 순서는 독립. 실험 ID: `pair=(repeat*14+pattern)*3+condition`(repeat 0~2, S01~S07/M01~M07 순서, 정상/250/1200 순서), `case=pair*2+mode`(Native=0, AMR=1). M05 TX1200 첫 반복 = pair 35 / case 070,071.

**정상 기준선의 주의점:** 정상 sham은 1200ms와 동일한 입력 시간표이다. 250ms 조건은 전환·최종 입력 유지 시점이 달라서 정상 1200ms 대비 위치 및 경로 오차를 계산하지 않는다(빈 값). 250ms는 Native/AMR 같은 입력끼리 비교한다. 짧은 손실의 정상 대비 정확한 경로 오차가 필요하면 250ms sham을 별도 추가해야 한다(현재 252회 계획에는 없음).

## 3. 설치 없이 정량 실험부터 실행

Python 3.9+ 권장. 정량 실험은 표준 라이브러리만 사용하며 OBS/FFmpeg 불필요. PowerShell에서 프로젝트 루트로 이동한다. 아래 `$UE`는 본인 설치 경로에 맞게 지정. 프로젝트 전체 빌드(Visual Studio Development Editor / Win64 또는 UE Build.bat), 이후 **모든 Unreal Editor 창 종료**. 기존 parallel runner와 마찬가지로 별도 worker 프로젝트를 외부 임시 폴더에 복제하고 PIE 포트를 분리한다.

```powershell
$UE = "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
# 먼저 M05 TX1200, Native/AMR 한 쌍 (2회)
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --pair 35 --repeats 1
# 전체 예비 84회, 2 workers
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --workers 2 --repeats 1
# 본 정량 252회, 2 workers
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --workers 2 --repeats 3
```

`--workers` 1~4. `--workspace "D:\UEWorkers"` 등은 원본 프로젝트 밖 폴더로 지정. `--timeout`은 worker 최대 실행 초(기본 14400), `--startup-timeout` 기본 600초. `--base-port` 기본 17800. 필요하면 `--keep-workers`로 작업 복사본을 남긴다. 실패 시 자동으로 복사본을 유지하며 `run_manifest.json`에 경로 기록. Ctrl+C 시 정지 후 가능한 자료 수집. Editor 내부에서 실행하려면 PIE 미실행 Output Log 명령 입력란에서 `Ravs.RunAmrCheckpoint`(252회) 실행, `Ravs.StopTxTests`로 중단. Editor 내 명령만으로 OBS 녹화는 하지 않음.

## 4. OBS 및 FFmpeg 최초 설치 (녹화할 때만)

Windows PowerShell:

```powershell
winget install -e --id OBSProject.OBSStudio
winget install -e --id Gyan.FFmpeg
```

공식 다운로드: <https://obsproject.com/download>, <https://ffmpeg.org/download.html>. OBS 28 이상에는 WebSocket v5가 기본 내장되어 있으므로 별도 WebSocket 플러그인 설치 불필요. 설치 후 새 PowerShell 창을 열고 프로젝트 루트에서:

```powershell
ffmpeg -version
ffprobe -version
python -m pip install -r Scripts/Experiments/B_OwnerRecovery/requirements_checkpoint_recording.txt
```

FFmpeg PATH가 안 잡히면 `--ffmpeg "C:\...\ffmpeg.exe" --ffprobe "C:\...\ffprobe.exe"` 직접 지정. libx264 포함 배포판 사용.

### OBS 초기 설정 (한 번)

1. OBS 실행 → 도구(Tools) → WebSocket 서버 설정(WebSocket Server Settings) → 서버 활성화. 기본 포트 4455, 인증 활성화, 비밀번호 설정. Python이 녹화 시작할 때 콘솔에서 비밀번호를 숨김 입력 받는다. 비밀번호를 문서/로그/공유 ZIP에 저장하지 않는다. 4455 외부 공개나 라우터 포트포워딩 불필요(127.0.0.1).
2. 장면 `AMR_Checkpoint` 생성, 소스 `윈도우 캡처` 추가. `Ravs.PlayDemo`를 한 번 실행하여 PIE Client 창을 선택, 화면 꽉 채우기(Ctrl+F). 자동 시험마다 창이 재생성되므로 창 일치 우선순위/미리보기 확인. 대상이 안정적으로 다시 선택되지 않으면 **별도의 실험용 모니터**에 `디스플레이 캡처`를 설정하고 PIE 창이 그 모니터에 표시되게 한다. 데스크톱/다른 앱/개인정보가 녹화되지 않도록 화면 정리. OBS 미리보기에서 캐릭터/HUD가 실제 보이는지 확인한다. 소스 자동 재선택은 아직 구현하지 않았다.
3. 설정 → 비디오: 기본/출력 해상도 1920×1080, 공통 FPS 값 60. 출력 → 녹화: MKV, 녹화 경로 여유 있는 로컬 디스크, 하드웨어 H.264 인코더(NVENC/QSV/AMF 등 사용 가능 시). 자동 remux는 끈다. 마이크/데스크톱 오디오 불필요하면 비활성. 시험 창 크기/캡처 영역/카메라를 Native와 AMR에서 동일 유지. OBS Studio 실행 상태로 남기고 UE Editor 종료. 이미 OBS 녹화 중이면 먼저 종료.
4. 녹화 중 PC 절전/잠금/화면 최소화/다른 프로그램으로 화면 덮기 금지. 복제 worker 1개만 허용. 영상 부하가 정량 결과에 영향을 줄 수 있어 정량 실험과 구분한다. 84회 녹화 시 raw + MP4 + pair MP4 저장 공간을 넉넉히 확보한다.

## 5. 녹화 시험 실행

```powershell
# OBS를 먼저 실행한 상태. M05 TX1200 2회만 검증
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --record --pair 35 --repeats 1
# 모든 14×3×2 = 84회 자동 녹화 (1 worker)
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --record --repeats 1
```

비밀번호 입력 후 실행기는 다음 단계를 자동화한다. UE가 실제 Pawn 및 AMR mode/generation 준비 완료를 확인하여 `ready.flag` 작성 → OBS StartRecord 성공/활성 확인 → Python `recording.flag` 원자적으로 기록 → UE 1초 프리롤 후 t=0 epoch 신호 → 입력/손실/회복 진행 → CSV metadata 생성 → OBS StopRecord → 반환된 실제 파일 경로를 해당 case 번호로 이동. 다음 case는 녹화 준비 신호까지 대기. OBS 장애/UE 타임아웃/중단은 manifest에 남기고 가능한 raw 파일 보존. OBS에 남아 있는 녹화/파일이 있는지는 실패 후 수동 확인. 영상은 끝난 뒤 FFmpeg로 t=0 근사 절단, 1080p60 MP4 변환, Native 왼쪽/AMR 오른쪽(각 960×540, 전체 1920×540) 무음 합성. FFprobe로 17.5초 이상과 영상 스트림을 확인한다. 화면이 실제로 게임인지 자동 판정하지 않으므로 pilot 재생 검토 필수.

- 시간 정렬은 UE epoch 파일과 OBS recording duration의 약 100ms 폴링(추가 RPC/OS 지연 가능) 기반 **근사**이다. 프레임 동기화는 보장하지 않는다. HUD t값 및 loss 표시를 사용해 필요하면 원본 재정렬. OBS 인코더 중복 프레임과 실제 게임 FPS는 구별. 영상 비교는 설명/정성 분석용이고 정량 지표는 CSV에서 계산한다.
- 자동 HUD: case ID 패턴/모드/네트워크/반복/경과 시간/스크립트 현재 입력/게임 delta 기반 FPS/Root 및 Display 오차/AMR 상태·debt. 화면의 W/D/S/A는 실제 입력 의도 스크립트; Mover 소비 로그가 실제 입력 검증의 기준. 기존 위치 궤적/서버 proxy 사용. 실제 권위 서버 애니메이션을 캡처한 별도 영상은 아님.

## 6. 결과 파일과 검증

`Saved/AmrCheckpointParallel/<timestamp>_<id>/`

- `run_manifest.json`: execution_complete, validation_complete, video.complete(녹화 시), 누락/실패/Worker 종료 코드 및 임시 복사 경로. 모두 성공이어야 완전한 녹화 실행.
- `checkpoint_summary.csv`: case별 정량 지표. `checkpoint_summary_pairs.csv`: 동일 pair Native/AMR 차이(ON−OFF), 초기 서버 위치 차이. Native/AMR 정지/이동 초기 상태, 모드, 실제 client input 슬롯, server input 로그, metadata, sample 시각/공백, Native display==native 및 자체 isolation/fallback OFF 검사. 시작 서버 위치 차이가 5cm를 넘으면 pair/정상 참조 비교 실패 처리.
- 원본 `worker_XX/<run>/case_NNN_meta.csv`, `samples.csv`, `client_inputs.csv`, `server_inputs.csv`, `suite_status.txt`. `worker_XX_editor.log` 별도 보관. Editor 명령 실행은 `Saved/AmrCheckpointTests/<GUID>`에 직접 저장.
- `videos/case_070_raw.mkv`, `case_070.mp4`, `case_071_raw.mkv`, `case_071.mp4`, `pair_035_Native_left_AMR_right.mp4`, `recordings.json` (근사 offset). 84회 녹화 시 raw 84 + 개별 MP4 84 + 비교 MP4 42 = 최대 210개 영상. 본 정량 252회에는 녹화하지 않는 것을 권장.

지표: 서버 순변위/이동 거리/정상 Native 기준 endpoint 및 시간 정렬 평면 경로 평균·최대 오차(동일 시간표일 때), Root/Display-Server 거리 및 AUC, 최종 지속 수렴, debt 정산, Display 평면 순간 속도/POP 샘플 수/입력 반대 방향 변위, Camera 평면 순간 속도. 입력 반대 방향 변위는 자연 감속과 방향 전환도 포함해 러버 밴딩으로 단정하지 않는다. POP 샘플 수는 FPS 의존. 경로/카메라 속도는 관측 시각의 좌표 차분이며 동일 simulation frame ground truth가 아니다. `Applied` 또는 최종 동기화는 과거 실제 이동 경로 전체 재현의 증명이 아니다. 순변위가 상쇄되는 W→S 및 W→D→S→A는 특히 전체 궤적도 확인한다.

재분석:

```powershell
python Tools/Analysis/B_OwnerRecovery/analyze_amr_checkpoint.py "Saved/AmrCheckpointTests/<GUID>" --repeats 3 --out "Saved/checkpoint_summary.csv"
# pilot: --repeats 1 --pair 35 추가
```

파일 누락/실험 중단/잘못된 입력은 INVALID 또는 missing으로 구분하며, AMR 성능 자체가 나쁘다는 이유로 실행 실패 처리하지 않는다. 여러 worker 폴더를 재분석할 때 GUID 디렉터리를 각각 인자로 전달. `MEASURED`는 유효 계측이지 성능 PASS가 아니다.

## 7. 현재 검증과 남은 단계

- C++17 독립 테스트: 84/252 ID·worker 분할·pair 35·14패턴/두 window 타이밍, 기존 AMR core 및 관측 테스트 통과.
- Python 합성 테스트: 84개 조건의 입력 계측 및 누락 슬롯 감지, Native bypass 위반, 정상 참조 조건, paired CSV, 녹화 fake OBS handshake/중단 및 기존 108개 분석 회귀 통과.
- FFmpeg/FFprobe: 합성 색상 영상 두 개를 실제 trim/MP4/hstack 변환 및 길이 검사 성공. 게임 영상 또는 OBS 실제 캡처 결과 아님.
- 미검증: UE 5.8 UHT/UBT/Windows linker 및 PIE, BP/맵 환경, 실제 FPS 및 Native/AMR 성능, OBS 실제 캡처/창 자동 재선택, 동기화 오차. 실제 측정 결과는 아직 없음. 먼저 pair 35 정량 및 녹화를 각각 2회 시험하고 로그·영상이 정상일 때 예비/본 실험으로 확장한다.

## 8. 2026-12-07 실행 기록

- UE 5.8.3 Development Editor / Win64 빌드는 관리자 권한으로 성공했다. 비관리자 빌드에서는 Unreal Build Accelerator가 `C:\ProgramData\Epic\UnrealBuildAccelerator\sessions`를 생성하지 못했다.
- Python 3.12 독립 Checkpoint 테스트 4개가 통과했다. `obsws-python` 1.8.1은 이미 설치되어 있었다.
- `run_amr_checkpoint.py`의 Windows `tasklist` 사전검사를 수정했다. 필터 결과가 없을 때 반환되는 종료 코드 1을 오류로 처리하지 않도록 한 최소 수정이다.
- 실제 pair 35 정량 실행에서 Native/AMR case 070/071 모두 `MEASURED`로 생성되었으나, 시작 서버 위치가 500cm 달라 paired comparison은 INVALID 처리되었다. 이 결과는 성능 판정에 사용하지 않는다.
- OBS 실제 녹화는 OBS WebSocket 비밀번호와 `AMR_Checkpoint` 장면의 PIE Client 캡처 소스 확인이 필요하므로 아직 실행하지 않았다.
- 자동 시각화는 `--visualize` 또는 `--record`로 활성화하며, 기본 정량 실행은 시각화를 끈다. `--technical-view`는 기존 4색 Trail을 표시한다. 자동 시각화는 기존 `DrawTrails`를 재사용하고, 손실 시작/종료 및 입력 전환 위치와 범례만 추가한다.
- 실제 `--visualize --pair 35 --repeats 1` 실행에서 Native/AMR 두 case가 모두 종료되었고, samples CSV 최대 시각은 18.00초였다. 이후 3초는 화면 Trail 유지 구간으로 동작하도록 빌드했다. paired 비교는 기존과 동일하게 시작 위치 500cm 차이로 무효였다.

## 9. Checkpoint 수동 연속 녹화 패치 (Manual Record v1.1)

### 실행

최신 AIReplication 프로젝트에 변경 파일을 덮어쓴 후 Development Editor / Win64 전체 빌드. 에디터를 종료하고 프로젝트 루트에서 PowerShell 실행:

```powershell
$UE = "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" # 실제 경로로 변경
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --manual-record --pair 35
# pilot 성공 및 영상 확인 후 전체 84회
python Scripts/Experiments/B_OwnerRecovery/run_amr_checkpoint.py --editor "$UE" --manual-record
```

`python` 대신 실제 Python이 연결된 `py`를 사용해도 된다. 수동 녹화 모드는 OBS WebSocket, obsws-python, FFmpeg를 요구하지 않는다. OBS에서 게임 화면을 직접 캡처하고, 첫 PIE 클라이언트에 `START YOUR MANUAL RECORDING | start in 15.0s`가 표시될 때 직접 녹화를 시작한다. 이후 입력/손실/Native-AMR 전환/CSV 저장은 자동. 84회가 끝나고 실행기가 결과 경로를 출력하면 OBS를 직접 종료한다. 새 PIE 창마다 캡처 연결이 유지되는지 pilot으로 먼저 확인. 캡처 연결 실패 시 실험 전용 디스플레이 캡처 사용 가능(개인정보 및 다른 창 노출 주의). 실험 도중 WASD 등을 누를 필요 없음.

### 시간과 실행 정책

- 1 worker, 1 repeat 고정. 14 patterns × 3 network × 2 modes = 84 cases (pair 35 지정 시 2 cases). `--record`와 동시 사용 불가.
- 첫 번째 **선택된** case가 준비된 뒤 15초 프리롤. 이후 1초 프리롤만 유지(초기 위치, 속도 안정화/계측용). 첫 실험 준비 이전 프로젝트 복제 및 에디터 로딩 시간은 별도.
- 측정 18초 및 기존 2초 loss onset / 4.5초 stop / 250·1200ms 손실 조건 유지. 기존 추가 3초 표시 구간을 수동 모드에서만 제거. PIE 종료/다음 실행 감시 간격 0.5→0.1초. fresh PIE와 AMR generation warmup(.65초)은 유지; 이전 case의 이동/복구 상태를 재사용하지 않음.
- 순수 프리롤+측정 시간 84×19+14=1610초(26분 50초), pilot 52초. 실제 실행은 PIE 및 프로젝트 준비, 로딩, 저장, warmup에 따라 더 오래 걸림. 프리롤 15초가 반복되지 않음.
- 결과 CSV와 manifest 위치는 기존 Saved/AmrCheckpointParallel 유지. manifest에 manual_record, visualize, technical_view, first_preroll_s, subsequent_preroll_s, postroll_s 기록. OBS 영상은 사용자가 지정한 녹화 경로에 별도 저장하며 자동 분할/합성하지 않음.

### 시각화/비교 공정성 수정

- Checkpoint에서는 맵의 PlayerStart를 이름 순으로 선택하여 동일한 시작점 사용. 기존 SpawnCollisionHandling 유지. 실제 t=0에서 서버와 클라이언트 위치(5cm), 회전(5도), 초기 속도(5cm/s 이하) 및 해당 worker의 첫 case 서버 위치(5cm)/회전(1도) 검증. 위반 시 `initial_pose_mismatch`로 중단. 기존 paired 분석의 5cm 기준 유지; 서로 다른 worker의 결과는 분석기의 초기 위치 검사로 검증. PlayDemo 및 기존 TX/AMR suite의 spawn 선택은 변경하지 않음. 실제 맵의 선택된 PlayerStart와 PIE 정렬은 Windows pilot으로 확인 필요.
- 자동 시각화에서 t=0부터 전체 18초 경로(기존 자동 OBS/visualize 모드는 최대 21초)를 보존. 30Hz 샘플링, 250ms 초과 관측 공백은 선으로 연결하지 않음. 개별 case PIE 초기화로 이전 경로와 입력 마커 제거. 흰색 입력 마커에 입력 및 시각 표시. 기존 손실 시작/종료 마커와 POP 표시 유지.
- `--manual-record`는 Technical View와 상세 HUD를 자동 활성화. 초록 Display / 자홍 Server / 빨강 Root / 파랑 Native / 조건부 노랑 Server Plan / 조건부 하늘색 Next Velocity 유지. 기술 모드에서도 위치가 충분히 떨어질 때 서버 위치에 client pose silhouette 표시(권위 서버 애니메이션 캡처가 아님). 실제 경로 좌표 변경 없음. HUD에서 case ID, 모드, loss, 입력, FPS, 위치 차이, AMR 상태 및 debt 확인.
- 자동 측정과 녹화에 영향을 줄 수 있는 debug rendering 비용은 그대로 존재하므로 수동 녹화 실험은 중간 시각 점검용으로 분류. 자동 OBS 모드와 기존 정량 실험 옵션은 보존. 기존 자동 OBS 영상 trim 길이 18초는 변경하지 않음.

### 검증 범위

독립 C++17 plan 테스트와 Python fixture/launcher/OBS mock 테스트를 실행함. UE 5.8.3 실제 빌드 및 PIE, 15초 HUD, 고정 PlayerStart, OBS 캡처는 이 패치 작성 환경에서 실행하지 못함. 먼저 `--manual-record --pair 35`를 통해 Native/AMR 시작 위치와 화면 및 CSV 유효성을 확인한다. 84회 단일 반복은 탐색적 점검이며 통계적 일반화 용도가 아님.

## 10. Editor 콘솔 직접 실행 (Manual Record v1.2)

Manual Record v1.1 위에 적용하는 추가 패치. 기존 에디터를 열고 PIE를 실행하지 않은 상태에서 Window → Developer Tools → Output Log의 명령 입력란에 다음을 입력한다.

```text
t.MaxFPS 60
Ravs.RunAmrManualRecord 35
```

위 명령은 pair 35(M05 / 1200ms) 두 case만 수행한다. 확인 후 전체 실행: `Ravs.RunAmrManualRecord`. 인자 없음은 84회, pair ID 0~41 지정 시 2회. 첫 준비 15초, 이후 1초, 측정 18초, 추가 hold 0초. Technical View 및 상세 HUD 활성화. 자동 OBS 연결 없음. 정상 에디터에서 새 PIE를 자동 시작/종료하며 에디터 프로세스는 유지한다. `Ravs.StopTxTests`로 중단 가능. FPS 상한은 수동 설정이며 실험 이후 이전 값으로 복원할 것.

CSV 및 suite_status.txt는 `Saved/AmrCheckpointTests/<GUID>/`에 직접 저장된다. Output Log에 실제 경로와 finished/failed 메시지가 표시된다. Python 없이 실험 가능하나 자동 summary/paired 분석과 manifest는 생성되지 않으므로 필요 시 별도로 `python Tools/Analysis/B_OwnerRecovery/analyze_amr_checkpoint.py "Saved/AmrCheckpointTests/<GUID>" --repeats 1 --out "Saved/checkpoint_summary.csv"` 실행 (pilot은 `--pair 35` 추가). 기존 Python 실행기 및 기존 콘솔 명령은 유지. 정상 에디터를 열기만 하면 실험이 자동 시작되는 방식은 아니며 명시적 콘솔 명령으로 시작한다.

정적 변경 검사 및 독립 C++ plan 테스트를 수행했다. UE 컴파일/실제 PIE/녹화는 미검증. v1.1의 시작 위치 검증 및 시각화 정책은 변경하지 않았다.

## v1.3 — Manual Record: 10초 입력 및 적응형 관측 종료

- `Ravs.RunAmrManualRecord` (84회), `Ravs.RunAmrManualRecord 35` (M05/TX1200 Native+AMR 2회). v1.2의 에디터 명령, 시작 위치 검증, 전체 Trail, Technical View 및 최초 15초/이후 1초 준비 시간을 유지한다. Python `--manual-record`도 동일한 정책을 사용한다.
- 실험 시작 2초에 손실 시작, 손실 중 입력 슬롯과 기간은 동일. 손실 종료 후 마지막 입력을 10초까지 유지한다(NONE/STOP 패턴의 마지막 입력은 계속 NONE). 10초부터 모든 입력을 해제한다.
- 10초 이후 손실 해제, 입력 0, Root/Display 각각의 서버와의 거리 <=10cm, 서버/Root/Display 속도 <=5cm/s, AMR ON의 경우 서버 및 클라이언트 AMR busy 해제, 클라이언트 presentation idle, 서버 잔여 segment 0 및 debt <=0.1cm를 확인한다. 1초 동안 연속 만족하면 종료한다. 관측 간격 100ms 초과 또는 조건 위반 시 연속 시간을 초기화한다. 속도는 Display의 실제 연속 관측 위치 차분으로 계산한다.
- 최초 가능한 종료는 11초, 최대는 18초에 도달한 첫 post-tick이다(프레임 단위 오차 존재). 조기 종료 시에도 마지막 post-tick 샘플을 저장하고 다음 PIE를 시작한다. 18초까지 안정 조건에 도달하지 못하면 정상적인 관측 결과로 저장한다. 인프라 실패와 구분한다.
- `checkpoint_manual_v13` 메타데이터: `input_stop_s=10`, `actual_end_s`, `end_reason=stable_sync|observation_limit`. 샘플에 `server_speed_cm_s`, `display_speed_cm_s`, `manual_stable`을 추가한다. `stable_sync`는 현재의 정지/동기화 확인이며 누락된 이동 경로 복구 성공을 의미하지 않는다. AMR 거부/만료 상태도 따로 분석해야 한다.
- 기존 `Ravs.RunAmrCheckpoint`, 기존 OBS 자동 녹화 및 54/108회 구형 실험은 기존 시간표를 유지한다. 분석기는 v1과 v1.3을 모두 읽지만 다른 시간표의 pair를 비교하지 않는다. 가변 종료 구간의 AUC, 누적 거리/POP, 경로 오차 평균/최대는 단순 차이를 출력하지 않는다. 정상망 경로 오차는 공통 시간 교집합에서 계산하고 종료 위치는 각 관측 종료 위치로 해석한다. 250ms 조건은 기존대로 정상망 기준 경로 비교에서 제외한다.
- 84회 순수 시간은 17분 2초(모두 11초)~26분 50초(모두 18초), 최초 15초/이후 1초 포함, PIE 로딩/웜업 제외. 이동 거리가 늘어났으므로 맵 경계/장애물 여부를 pair 35와 직진 조건에서 실제 확인할 것.
- 검증: 독립 C++ 계획/안정 게이트 테스트, Python 6개 테스트 통과(합성 입력 및 모의 녹화). Unreal 전체 빌드, PIE 및 실제 동기화 종료 시간은 이 환경에서 검증하지 못했다.

## v1.4 — Manual Record: 바닥 궤적만 표시, Output Log 진행 정보

- `Ravs.RunAmrManualRecord` 및 Python `--manual-record`에만 간결한 표시 정책을 적용. 기존 v1.3의 84회/1회 반복, 최초 15초/이후 1초 준비, 10초 입력 종료, 11~18초 적응형 종료, fixed start 검증, CSV 스키마는 그대로 유지한다. `checkpoint_manual_v13`은 계측 스키마 식별자이므로 변경하지 않는다.
- 바닥의 자홍색 Server 권위 위치 궤적 및 현재 위치 링, 초록색 Client Display(보이는 Mesh 기준점) 궤적 및 현재 위치 링만 유지. 기존 실제 좌표 및 전체 case의 30Hz Trail 유지, 공간 오프셋 없음(기존의 바닥 위 소량 Z lift만 유지). 빨간 Root, 파란 Native, 노란 AMR 예상 계획선, 하늘색 속도 투영, Server Ghost, 입력 전환 마커, POP 강조, 모든 경로/속도/시간/범례 문자열 및 HUD를 수동 녹화에서 숨긴다.
- TX 손실 시작은 빨간 원(반경 62cm), 손실 종료는 노란 원(반경 76cm)으로 서버 발밑 좌표에 표시한다. 손실 상태 전환을 post-tick에서 관측한 위치이며 네트워크 시간의 프레임 단위 근사이다. 서버가 움직이지 않아 두 시점이 겹쳐도 다른 반경의 원을 볼 수 있다. 정상망에는 두 마커가 없다. 새 PIE마다 이전 Trail과 마커가 초기화된다. 노란 원은 실제 손실 종료 마커이며 AMR의 미래 계획이 아니다.
- Output Log `[AMR Checkpoint]` 검색: PREPARE(순번/전체, case ID, 패턴, Native/AMR, TX), READY(준비 시간; 첫 case에 `START MANUAL RECORDING NOW`), START, 실제 손실이 있는 경우 LOSS START/END(실험 시각), END(결과/종료 이유/관측 시간). 단일 pair 35에서는 순번 1/2, 2/2이며 case ID는 070, 071. 전체는 1/84~84/84. 첫 준비 시간은 로그로만 안내하며 게임 HUD 카운트다운은 제거. 로그는 매 프레임 출력하지 않는다.
- 기존 PlayDemo, 일반 `--visualize`, `--record`, 고정 시간 정량 시험의 표시/실행 정책은 유지한다. Python 수동 녹화에서는 technical_view 플래그를 보내지 않으며 manifest에도 false를 기록한다.
- 검증은 독립 계획/분석/실행기 테스트 및 소스 차분 검사. UE 전체 빌드와 실제 바닥 마커 렌더링, 녹화 화면 및 Output Log 표시 위치는 Windows pilot에서 확인해야 한다.
