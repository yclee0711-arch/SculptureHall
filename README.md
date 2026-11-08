# The Sculpture Hall

컴퓨터그래픽스 12조

Interactive 3D Virtual Exhibition. OpenGL 4.6 Core, C++17, GLFW, GLAD, GLM, Dear ImGui.

## Windows 빌드

필요한 것: Visual Studio 2022 ("C++를 사용한 데스크톱 개발" 워크로드, CMake 포함), Git

**방법 1: Visual Studio에서 폴더 열기**
1. Visual Studio 2022 → `폴더 열기` → `SculptureHall` 폴더 선택
2. CMake 구성이 자동으로 실행됨 (처음에는 GLFW, GLM, ImGui를 내려받느라 1~2분 걸림)
3. 시작 항목을 `SculptureHall.exe`로 고르고 F5

**방법 2: 명령줄 (x64 Native Tools Command Prompt)**
```
cmake -S . -B build
cmake --build build --config Release
build\Release\SculptureHall.exe
```

셰이더와 텍스처는 `assets/` 폴더에서 절대 경로로 읽기 때문에 exe를 어디서 실행해도 동작함.

## 조작법

| 키 | 기능 |
|---|---|
| WASD / Shift | 이동 / 달리기 |
| 마우스 오른쪽 드래그 | 시점 회전 |
| 마우스 휠 | 확대·축소 (FOV) |
| N | 낮 / 밤 조명 모드 |
| M | 렌더링 모드 (조명, normal, albedo) |
| P | 와이어프레임 |
| F1 | UI 표시 / 숨김 |
| F12 | 스크린샷 저장 (작업 폴더에 png) |
| Esc | 종료 |

보고서용 고정 시점 스크린샷: `SculptureHall.exe --shot out.png x y z yaw pitch [night]`

## 조각상 모델 넣기

`assets/models/`에 아래 이름으로 `.obj` 파일을 넣으면 자동으로 받침대 위에 올라감 (크기와 위치는 자동 정규화). 파일이 없으면 임시 구가 표시됨.

| 파일 이름 | 작품 | 재질 |
|---|---|---|
| `happy_buddha.obj` | 중앙 메인 작품 | 금 |
| `nike.obj` | 사모트라케의 니케 | 대리석 |
| `david.obj` | 다비드 | 대리석 |
| `thinker.obj` | 생각하는 사람 | 청동 |
| `venus.obj` | 밀로의 비너스 | 대리석 |
| `lucy.obj` | Lucy | 석고 |

- Stanford 3D Scanning Repository 모델은 `.ply` 형식이므로 MeshLab 또는 Blender에서 `.obj`로 내보내기.
- 원본 스캔은 수백만 폴리곤이라 로딩이 느림. 지금은 MeshLab의 `Quadric Edge Collapse Decimation`으로 10만~30만 폴리곤 정도로 줄여서 사용. (나중에 QEM을 직접 구현해 대체할 예정)
- 바닥, 벽, 천장 텍스처도 `assets/textures/floor.png`, `wall.png`, `ceiling.png`를 넣으면 절차적 텍스처 대신 사용됨.

## 구조

```
src/
  main.cpp       장면 구성, 렌더 루프, 입력, ImGui 패널
  Camera.*       1인칭 카메라, 벽/받침대 충돌
  Shader.*       셰이더 로드, uniform 설정
  Mesh.*         VAO/VBO/EBO, 프리미티브(사각형, 박스, 구), normal 계산
  ObjLoader.*    OBJ 로더 직접 구현, 높이 기준 정규화
  Texture.*      이미지 로드(stb_image), 절차적 텍스처(대리석 타일, 회벽, 천장)
assets/shaders/  scene.vert, scene.frag (Blinn-Phong, 스포트라이트, 감마 보정)
external/        glad (OpenGL 4.6 core 생성본), stb
```

## 현재 구현 상황 (중간 발표)

- [x] 닫힌 전시홀 (20m × 14m × 6m), 벽·바닥·천장 텍스처, 걸레받이
- [x] 받침대 6개, 조각상 OBJ 로딩 (직접 구현한 로더)
- [x] 방향광 + 조각상별 스포트라이트, 거리 감쇠, 톤 매핑, 감마 보정
- [x] 1인칭 카메라, 벽·받침대 충돌
- [x] ImGui: 조명, 재질, 렌더링 모드, 낮/밤 모드, 스크린샷
- [ ] PBR, Shadow mapping (다음 단계)
- [ ] 조각상 picking, 감상 모드
