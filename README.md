# The Sculpture Hall

컴퓨터그래픽스 12조

Interactive 3D Virtual Exhibition. OpenGL 4.6 Core, C++17, GLFW, GLAD, GLM, Dear ImGui.

![낮 전경](docs/final_day.jpg)

## Windows 빌드

필요한 것: Visual Studio 2022 ("C++를 사용한 데스크톱 개발" 워크로드, CMake 포함), Git

**방법 1: Visual Studio에서 폴더 열기**
1. Visual Studio 2022 → `폴더 열기` → `SculptureHall` 폴더 선택
2. CMake 구성이 자동으로 실행됨 (처음에는 GLFW, GLM, ImGui를 내려받느라 1~2분 걸림)
3. 위쪽 구성 목록에서 **x64-Release**를 고르면 더 빠름 (Debug도 동작함)
4. 시작 항목을 `SculptureHall.exe`로 고르고 F5

**방법 2: 명령줄 (x64 Native Tools Command Prompt)**
```
cmake -S . -B build
cmake --build build --config Release
build\Release\SculptureHall.exe
```

- 셰이더와 텍스처는 `assets/` 폴더에서 절대 경로로 읽기 때문에 exe를 어디서 실행해도 동작함.
- **첫 실행**에서는 조각상마다 QEM으로 LOD를 만들어서 몇 초 더 걸림. 결과는 `assets/cache/`에 저장되어 다음 실행부터는 바로 시작함.

## 조작법

| 키 / 마우스 | 기능 |
|---|---|
| WASD / Shift | 이동 / 달리기 |
| 마우스 오른쪽 드래그 | 시점 회전 (감상 모드에서는 작품 주위를 돎) |
| 마우스 휠 | 확대·축소 (걷기: FOV, 감상 모드: 거리) |
| 마우스 왼쪽 클릭 | 조각상 선택 (BVH 레이캐스트 picking) |
| 더블클릭 / F / Enter | 선택한 작품 감상 모드 (orbit 카메라) |
| Esc | 감상 모드 나가기 → 선택 해제 |
| Q / E | 선택한 작품 회전 |
| Z / X | 선택한 작품 축소 / 확대 |
| R | 선택한 작품 회전·크기 초기화 |
| N | 낮 / 밤 조명 모드 |
| L | 조명 모델 (PBR, Blinn-Phong, Toon) |
| M | 보기 모드 (조명, normal, albedo, SSAO만) |
| P | 와이어프레임 |
| H | 그림자 켜기 / 끄기 |
| T | 톤 매핑 (없음, Reinhard, ACES) |
| O | SSAO 켜기 / 끄기 |
| C | 큐레이터 모드 (LOD 색 + 와이어프레임 + 폴리곤 통계) |
| F1 | UI 표시 / 숨김 |
| F12 | 스크린샷 저장 (작업 폴더에 png) |

창을 닫으면 종료.

### 보고서용 고정 시점 스크린샷

```
SculptureHall.exe --shot out.png x y z yaw pitch [옵션...]
```

옵션: `night`, `blinn`, `toon`, `noshadow`, `nonormalmap`, `nossao`, `ao`, `curator`, `wire`, `normals`, `tonemap=0|1|2`, `lod=0|1|2`, `select=N`, `view=N`(N번 작품 감상 모드), `click=x,y`(창 비율 위치 클릭), `ui`(패널과 이름표 표시)

예: `SculptureHall.exe --shot thinker.png 0 1.7 7.5 -90 -8 view=3 ui`

## 구현 기능

자세한 설명과 코드 위치는 [docs/IMPLEMENTATION.md](docs/IMPLEMENTATION.md) 참고.

### Basics

| 요구사항 | 구현 |
|---|---|
| 전시 공간 | 20m × 14m × 6m 닫힌 홀(normal은 방 안쪽), 오크 마루와 회벽 텍스처 tiling, 포인트 벽과 전시 타이틀 패널, 입구와 복도, 걸레받이, 기둥 4개 |
| 전시 오브젝트 | 조각상 6점 (직접 구현한 OBJ 로더, normal 계산, 높이 정규화), 플린스 받침대와 작품명 명판, 벤치, 차단봉과 로프, 조명 레일 |
| 재질과 텍스처 | PBR 재질(금, 대리석, 청동, 석고), triplanar 색 텍스처 + normal 맵 |
| 조명 | 방향광, 천장 점광원 4개(천창 패널), 레일에 달린 조각상별 스포트라이트 6개(3000K), 거리 감쇠, 감마 보정 |
| 카메라 | 1인칭 걷기 + 벽·받침대·기둥 AABB 충돌, 감상용 orbit 카메라 |
| 오브젝트 조작 | 레이캐스트 picking으로 선택, 회전, 확대·축소, 중앙 작품 자동 회전 |
| UI (ImGui) | 작품 정보 패널(작가·제작 연도·소장처·재질·설명·스캔 출처), 가까이 가면 나타나는 이름표, 조명·재질·렌더링 설정, LOD 통계, FPS·삼각형 수 |
| 추가 인터랙션 | 조명 모델(PBR / Blinn-Phong / Toon), 보기 모드, 와이어프레임, 낮/밤 |

### Advanced

| 기능 | 구현 |
|---|---|
| PBR (Cook-Torrance) + HDR | GGX 분포, Smith 기하 항, Fresnel-Schlick. 16비트 float HDR 버퍼, 톤 매핑(Reinhard / ACES), 노출 조절 |
| Shadow mapping (PCF) | 스포트라이트 6개 + 방향광 = 깊이 맵 7장(2D 텍스처 배열), 하드웨어 비교 + 5×5 PCF |
| QEM decimation + LOD | Garland-Heckbert QEM을 직접 구현해 LOD 3단계(100% / 25% / 5%), 거리에 따라 자동 선택 |
| Normal transfer (vertex baking) | 줄어든 메시의 각 정점에서 원본 표면으로 광선을 쏴서 원본 normal을 가져옴 |
| SSAO (선택) | view 공간 normal/깊이 패스 → 반구 16샘플 차폐 → 깊이 인식 blur, 간접광과 점광원에 적용 |
| BVH (선택) | 삼각형 BVH를 직접 구현해 picking과 normal transfer에 사용 |

## 구조

```
src/
  main.cpp          장면 구성, 렌더 루프(그림자 → HDR 장면 → 톤 매핑 → UI), 입력, picking
  Scene.h           재질, 조명, 전시물, 앱 상태 구조체
  UI.cpp            ImGui 패널 (메인 설정, 작품 정보, 큐레이터 통계)
  Camera.*          1인칭 카메라와 충돌, 감상(orbit) 모드
  Shader.*          셰이더 로드, uniform 설정
  Mesh.*            VAO/VBO/EBO, 프리미티브(사각형, 박스, 구, 원기둥), normal 계산
  ObjLoader.*       OBJ 로더 직접 구현, 높이 기준 정규화
  Texture.*         이미지 로드(stb_image), 절차적 텍스처(오크 마루, 회벽), 명판·타이틀 글자 텍스처(stb_truetype)
  Decimate.*        QEM 메시 간략화, 정점 용접
  BVH.*             삼각형 BVH, 광선-삼각형 교차
  Lod.*             LOD 생성, normal transfer, 캐시 저장/읽기
  RenderTargets.*   그림자 맵 배열, HDR(MSAA) 버퍼, 최종 화면 버퍼
  Ssao.*            SSAO 패스 (geometry → 차폐 계산 → blur)
assets/shaders/
  scene.vert/frag   PBR / Blinn-Phong / Toon, 그림자, triplanar normal 맵
  depth.vert/frag   그림자 맵 패스
  post.vert/frag    톤 매핑, 감마 보정
  gbuffer.vert/frag SSAO용 normal/깊이
  ssao.frag, blur.frag  SSAO 계산과 노이즈 제거
assets/models/      조각상 OBJ 6개 (출처는 SOURCES.md)
assets/textures/    조각상 재질 텍스처 (출처는 SOURCES.md)
external/           glad (OpenGL 4.6 core 생성본), stb_image, stb_image_write
docs/               스크린샷, 구현 설명
```
