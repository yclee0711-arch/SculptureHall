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
| stb_truetype | Dear ImGui 1.91.5에 포함된 `imstb_truetype.h` | 명판·전시 타이틀 글자를 텍스처로 그림 | public domain / MIT | Dear ImGui에 포함 (별도 파일 추가 없음) |

## 3D 모델

모델을 내려받은 팀원(박기상)이 정리한 출처를 바탕으로, Sketchfab 원본 페이지에서 작성자·삼각형 수·라이선스를 다시 확인함 (2026-12-02). Sketchfab 모델 4개는 원본 페이지의 삼각형·정점 수가 저장소 파일과 정확히 일치함.

| 작품 | 파일 | 원본 제목 / 출처 | 작성자 | 출처 URL | 라이선스 | 삼각형 수 |
|---|---|---|---|---|---|---|
| Happy Buddha | `happy_buddha.obj` | The Stanford 3D Scanning Repository (OBJ 변환본: alecjacobson/common-3d-test-models) | Stanford Computer Graphics Laboratory | https://github.com/alecjacobson/common-3d-test-models , http://graphics.stanford.edu/data/3Dscanrep/ | 저장소 이용 조건에 따름 (출처 표기) | 98,601 |
| Lucy | `lucy.obj` | The Stanford 3D Scanning Repository (OBJ 변환본: alecjacobson/common-3d-test-models) | Stanford Computer Graphics Laboratory | https://github.com/alecjacobson/common-3d-test-models , http://graphics.stanford.edu/data/3Dscanrep/ | 저장소 이용 조건에 따름 (출처 표기) | 99,970 |
| David (두상) | `david.obj` | Sketchfab "David by Michelangelo" (미국 Sioux Falls Fawick Park의 실물 크기 청동 복제본을 사진 105장으로 스캔) | jerryfisher | https://sketchfab.com/3d-models/david-by-michelangelo-3a8f65d7db8e4ba7a0ea886e2b636128 | CC Attribution (CC BY) | 149,466 |
| The Thinker | `thinker.obj` | Sketchfab "The Thinker by Auguste Rodin" | Rigsters | https://sketchfab.com/3d-models/the-thinker-by-auguste-rodin-08a1e693c9674a3292dec2298b09e0ae | CC Attribution (CC BY) | 50,974 |
| Winged Victory of Samothrace | `nike.obj` | Sketchfab "Nike of Samothrace" | Ron (@zrhyes) | https://sketchfab.com/3d-models/nike-of-samothrace-997feba47892456280f6651f117ef936 | CC Attribution (CC BY) | 186,180 |
| Venus de Milo | `venus.obj` | Sketchfab "Venus de Milo (Aphrodite of Milos)" (SMK The Royal Cast Collection의 석고 캐스트 KAS434/1 스캔) | SMK - National Gallery of Denmark | https://sketchfab.com/3d-models/venus-de-milo-aphrodite-of-milos-53082b5d6cef4c34a9701a2a24f58075 | CC0 Public Domain | 274,243 |

- CC BY 모델(다비드, 생각하는 사람, 니케)은 작성자, 제목, 출처, 라이선스를 표기하면 수정해서 사용할 수 있음. 비너스는 CC0(퍼블릭 도메인)이라 표기 의무는 없지만 과제 규정에 따라 기재함.
- 프로젝트 안에서의 수정: 모델 파일은 그대로 두고, 프로그램이 불러올 때 높이 기준으로 크기와 위치를 정규화(`normalizeToHeight`)하고 정점을 용접한 뒤 QEM으로 LOD 1·2를 만듦. LOD 메시는 `assets/cache/*.lod`에 저장되는 파생 데이터(저장소에는 올리지 않음).
- 재질: 해피 붓다 = 금, 생각하는 사람 = 청동, 니케·다비드·비너스 = 대리석, 루시 = 석고.

## 텍스처

### 전시홀 (절차적 생성)

바닥(오크 마루), 벽과 천장(회벽) 텍스처는 `src/Texture.cpp`에서 절차적으로 생성하며 외부 asset을 사용하지 않음. 벤치, 차단봉, 조명 기구, 명판, 전시 타이틀 패널 등 소품도 모두 코드로 만든 기본 도형임.

명판의 작품명과 입구 전시 타이틀("THE SCULPTURE HALL")도 이미지 파일 없이 `src/Texture.cpp`의 `plaqueText`, `titlePanel`이 실행할 때 텍스처로 그림. 글꼴은 저장소에 넣지 않고 PC에 설치된 시스템 글꼴을 읽음 (Windows: Georgia Bold, 없으면 Georgia → Times New Roman Bold → Times New Roman 순서. 모두 없으면 글자 없는 빈 판으로 표시).

### 조각상 재질 (외부 이미지)

| 파일 | 재질 | 원본 에셋 | 출처 URL | 라이선스 | 사용처 |
|---|---|---|---|---|---|
| `gold_color.jpg`, `gold_normal.jpg` | 금 | ambientCG Metal048C | https://ambientcg.com/view?id=Metal048C | CC0 | 해피 붓다 |
| `bronze_color.jpg`, `bronze_normal.jpg` | 청동 | ambientCG Metal008 | https://ambientcg.com/view?id=Metal008 | CC0 | 생각하는 사람 |
| `marble_color.jpg`, `marble_normal.jpg` | 대리석 | ambientCG Marble021 | https://ambientcg.com/view?id=Marble021 | CC0 | 니케, 다비드, 비너스 |
| `plaster_color.jpg`, `plaster_normal.jpg` | 석고 | ambientCG Plaster002 | https://ambientcg.com/view?id=Plaster002 | CC0 | 루시 |

- ambientCG 2K JPG 세트 중 Color와 NormalGL(OpenGL 방식 normal 맵) 두 장만 사용하고 위 이름으로 바꿈. CC0(퍼블릭 도메인)이라 표기 의무는 없지만 과제 규정에 따라 기재함.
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
- 작품 정보 패널을 항목별로 나열하도록 정리하고 작품 설명을 보강한 것, 명판에 작품명 넣기, 입구 전시 타이틀 패널도 Claude(Anthropic)의 도움으로 작성함.
- 출처 정리(이 문서)도 Claude의 도움을 받아 작성함. 모델과 텍스처의 출처 정보는 팀원(박기상)이 정리했고, Sketchfab 원본 페이지의 라이선스와 삼각형 수는 Claude가 브라우저로 다시 확인함.
