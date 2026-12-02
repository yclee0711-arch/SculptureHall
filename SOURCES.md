# 외부 라이브러리 및 Asset 출처

## 라이브러리

| 이름 | 버전 | 용도 | 라이선스 | 승인 |
|---|---|---|---|---|
| GLFW | 3.4 | 창, 입력 | zlib | 과제 지정 |
| GLAD (glad2 생성기) | OpenGL 4.6 core | GL 함수 로더 | MIT / 생성 코드 public domain | 과제 지정 |
| GLM | 1.0.1 | 수학 | MIT | 과제 지정 |
| Dear ImGui | 1.91.5 | UI | MIT | 과제 지정 |
| stb_image | 2.30 | 텍스처 이미지 로드 | public domain / MIT | **사전 승인 필요** |
| stb_image_write | 1.16 | 스크린샷 저장 | public domain / MIT | **사전 승인 필요** |

## 3D 모델

❓ 표시는 아직 확인하지 못한 항목. 모델을 내려받은 사람이 원본 페이지에서 확인 후 채울 것.

| 작품 | 파일 | 제작자 / 출처 | 출처 URL | 라이선스 | 삼각형 수 | 수정 사항 |
|---|---|---|---|---|---|---|
| Happy Buddha | `happy_buddha.obj` | Stanford Computer Graphics Laboratory (Stanford 3D Scanning Repository), alecjacobson/common-3d-test-models에서 OBJ로 받음 | https://github.com/alecjacobson/common-3d-test-models , http://graphics.stanford.edu/data/3Dscanrep/ | Stanford 3D Scanning Repository 이용 조건 (출처 표기) | 98,601 | ❓ |
| Winged Victory (Nike of Samothrace) | `nike.obj` | Sketchfab, Ron ❓ | ❓ | ❓ | 186,180 | ❓ |
| David (머리 부분 흉상) | `david.obj` | Sketchfab, jerryfisher | ❓ | ❓ | 149,466 | ❓ |
| The Thinker | `thinker.obj` | Sketchfab, Rigsters (2017 3D 스캔) | https://skfb.ly/6YwPH ❓ | CC BY 4.0 ❓ | 50,974 | ❓ |
| Venus de Milo | `venus.obj` | Sketchfab, SMK - National Gallery of Denmark (The Royal Cast Collection 석고 캐스트 스캔) | https://sketchfab.com/3d-models/venus-de-milo-aphrodite-of-milos-53082b5d6cef4c34a9701a2a24f58075 ❓ | ❓ | 274,243 | ❓ |
| Lucy | `lucy.obj` | Stanford Computer Graphics Laboratory (Stanford 3D Scanning Repository), alecjacobson/common-3d-test-models에서 OBJ로 받음 | https://github.com/alecjacobson/common-3d-test-models , http://graphics.stanford.edu/data/3Dscanrep/ | Stanford 3D Scanning Repository 이용 조건 (출처 표기) | 99,970 | ❓ |

- 수정 사항 열: 폴리곤을 줄였는지(어떤 도구로 몇 개에서 몇 개로), 포맷을 변환했는지 적을 것.
- 크기와 위치는 프로그램이 불러올 때 `normalizeToHeight`로 자동 정규화하며, 파일 자체는 그대로 사용.

## 텍스처

### 전시홀 (절차적 생성)

바닥(오크 마루), 벽과 천장(회벽) 텍스처는 `src/Texture.cpp`에서 절차적으로 생성하며 외부 asset을 사용하지 않음. 벤치, 차단봉, 조명 기구, 명판 등 소품도 모두 코드로 만든 기본 도형임.

### 조각상 재질 (외부 이미지)

| 파일 | 재질 | 출처 | 출처 URL | 라이선스 |
|---|---|---|---|---|
| `gold_color.jpg`, `gold_normal.jpg` | 금 | ❓ | ❓ | ❓ |
| `marble_color.jpg`, `marble_normal.jpg` | 대리석 | ❓ | ❓ | ❓ |
| `bronze_color.jpg`, `bronze_normal.jpg` | 청동 | ❓ | ❓ | ❓ |
| `plaster_color.jpg`, `plaster_normal.jpg` | 석고 | ❓ | ❓ | ❓ |

- 저장소의 파일은 모두 2048×2048. 일부 파일의 메타데이터에는 Substance Designer로 만든 4K~8K 원본이라고 기록되어 있음.
- 조각상에는 UV가 없는 모델이 많아서 triplanar 방식으로 입힘 (`scene.frag`). 금과 청동은 코드에서 albedo 색을 곱해 색조를 조정함.

## 참고한 알고리즘

| 기능 | 참고 |
|---|---|
| QEM 메시 간략화 | M. Garland, P. Heckbert, "Surface Simplification Using Quadric Error Metrics", SIGGRAPH 1997 |
| PBR (Cook-Torrance, GGX, Smith, Schlick) | B. Karis, "Real Shading in Unreal Engine 4", SIGGRAPH 2013 Course |
| ACES 톤 매핑 근사 | K. Narkowicz, "ACES Filmic Tone Mapping Curve", 2016 |
| Triplanar normal 맵 (whiteout blend) | B. Golus, "Normal Mapping for a Triplanar Shader", 2017 |
| 광선-삼각형 교차 | T. Möller, B. Trumbore, "Fast, Minimum Storage Ray-Triangle Intersection", 1997 |
| SSAO | M. Mittring, "Finding Next Gen: CryEngine 2", SIGGRAPH 2007 Course (normal 반구 샘플링 방식은 LearnOpenGL "SSAO" 장 참고) |

## 생성형 AI 사용 내역

- 중간 발표 프로토타입의 코드 골격(CMake 설정, 카메라, 셰이더, 메시, OBJ 로더, 절차적 텍스처, 조명 셰이더, ImGui 패널)을 Claude(Anthropic)의 도움으로 작성함.
- 기말 발표 버전의 다음 기능도 Claude(Anthropic)의 도움으로 작성함: PBR 셰이더와 HDR/톤 매핑, Shadow mapping(PCF), triplanar 텍스처와 normal 맵, QEM 간략화와 LOD, normal transfer, BVH와 picking, 감상(orbit) 카메라, 작품 조작, 기둥과 점광원, ImGui 작품 정보·큐레이터 패널.
- 전시장 디자인 개선(오크 마루, 포인트 벽, 입구와 복도, 플린스 받침대와 명판, 벤치, 차단봉, 조명 레일과 스포트 기구, 천창 패널, 작품 이름표)과 SSAO도 Claude(Anthropic)의 도움으로 작성함.
- 출처 정리(이 문서)도 Claude의 도움을 받아 작성했으며, ❓ 항목은 팀원이 직접 확인해야 함.
