# 구현 설명

기능별로 **무엇을 했는지, 어떻게 동작하는지, 코드 어디에 있는지, 발표에서 어떻게 보여주는지**를 정리함.

## 한 프레임이 그려지는 순서

```
입력 처리 → 카메라 이동/감상 모드 → picking → LOD 선택
  1) 그림자 패스   조명마다 빛의 시점에서 깊이만 그림        (depth.vert/frag → ShadowMaps)
  2) SSAO 패스     normal/깊이 → 주변 차폐 → blur (절반 해상도) (gbuffer, ssao, blur → Ssao)
  3) 장면 패스     HDR(16비트 float, 4x MSAA) 버퍼에 그림   (scene.vert/frag → HdrTarget)
  4) 톤 매핑 패스  HDR → 0~1 범위로 압축, 감마 보정         (post.vert/frag → ColorTarget)
  5) ImGui         이름표와 패널을 위에 그림
  6) 화면에 복사, 스크린샷은 4)의 버퍼에서 읽음

움직이지 않는 물체(벽, 기둥, 받침대, 벤치, 조명 기구 ...)는 `Prop` 목록 하나에 모아 두고 세 패스가 같이 씀. `castsShadow`가 켜진 것만 그림자 패스에 들어감.
```

코드: `src/main.cpp`의 `while (!glfwWindowShouldClose(window))` 루프

---

## Advanced 1. PBR (Cook-Torrance) + HDR / 톤 매핑

**무엇**: 재질을 `metallic`(금속인가)과 `roughness`(거친가) 두 값으로 표현하고, 물리 법칙(에너지 보존, 미세면 이론)에 맞춰 반사를 계산함.

**어떻게** (`assets/shaders/scene.frag`의 `shadePBR`)

| 항 | 의미 | 함수 |
|---|---|---|
| D (GGX) | 표면의 미세면 중 빛을 눈으로 반사하는 방향을 향한 비율. 거칠수록 하이라이트가 넓고 약함 | `distributionGGX` |
| G (Smith) | 미세면끼리 서로 가려서 빛이 막히는 비율 | `geometrySmith` |
| F (Schlick) | 비스듬히 볼수록 반사가 강해지는 현상 | `fresnelSchlick` |

- 반사광 = D·G·F / (4·(N·V)·(N·L)), 확산광 = (1-F)(1-metallic)·albedo/π
- 비금속은 4%만 반사(F0 = 0.04)하고, 금속은 자기 색으로 반사(F0 = albedo)하며 확산광이 없음 → **금·청동과 대리석·석고의 차이가 값 두 개로 자연스럽게 나옴**
- 간접광은 위쪽이 밝은 환경을 가정한 근사 (금속이 완전히 까맣게 보이지 않도록)

**HDR**: 장면을 16비트 float 버퍼(`HdrTarget`, `src/RenderTargets.cpp`)에 그려서 1.0보다 밝은 값도 보존함. 그다음 `post.frag`에서 노출을 곱하고 톤 매핑(Reinhard 또는 ACES)으로 압축함.

**재질 값** (`src/main.cpp`)

| 재질 | metallic | roughness |
|---|---|---|
| 금 (Happy Buddha) | 1.0 | 0.28 |
| 청동 (생각하는 사람) | 0.9 | 0.4 |
| 대리석 (니케, 다비드, 비너스) | 0.0 | 0.32 |
| 석고 (Lucy) | 0.0 | 0.85 |

**시연**
- `L` 키: PBR ↔ Blinn-Phong ↔ Toon 비교 (같은 재질 값을 각 모델로 변환)
- `T` 키: 톤 매핑 없음 ↔ Reinhard ↔ ACES. 밤 모드에서 "없음"으로 두면 스포트라이트 아래가 하얗게 날아가는 게 보임
- 작품 정보 패널의 Material에서 metallic·roughness를 바꾸면 실시간으로 변함

| PBR | Blinn-Phong | Toon |
|---|---|---|
| ![](final_pbr.jpg) | ![](final_blinn.jpg) | ![](final_toon.jpg) |

| ACES 톤 매핑 | 톤 매핑 없음 (1.0에서 잘림) |
|---|---|
| ![](final_night_view.jpg) | ![](final_tonemap_none.jpg) |

---

## Advanced 2. Shadow mapping (PCF)

**무엇**: 스포트라이트 6개와 방향광 1개가 조각상, 받침대, 기둥의 그림자를 바닥과 벽에 드리움.

**어떻게**
1. **그림자 패스**: 조명마다 빛의 위치에서 장면을 그려 "빛에서 가장 가까운 표면까지의 깊이"를 저장 (`depth.vert`). 7장을 2D 텍스처 배열 한 개에 layer로 담음 (`ShadowMaps`, layer 0~5 = 스포트라이트, 6 = 방향광)
   - 스포트라이트: 원근 투영 (원뿔 각도 + 여유), 방향광: 직교 투영 (방 전체)
2. **장면 패스**: 픽셀을 빛의 좌표로 옮긴 깊이와 저장된 깊이를 비교. 더 멀면 무언가가 가리고 있으므로 그림자 (`scene.frag`의 `shadowFactor`)
3. **PCF**: 주변 5×5 위치를 비교해 평균 → 경계가 부드러움. 텍스처를 `GL_COMPARE_REF_TO_TEXTURE` + `GL_LINEAR`로 설정해서 한 번 읽을 때마다 하드웨어가 4텍셀 비교를 보간해 줌
4. **shadow acne 방지**: 그림자 패스에서 `glPolygonOffset`으로 깊이를 뒤로 밀고, 비교할 때는 normal 방향으로 위치를 조금 밀어냄(normal offset)

**성능**: 그림자 패스에서는 조각상을 LOD1(25%)로 그림. 그림자 모양은 거의 같고 삼각형은 1/4.

**시연**: `H` 키로 켜고 끄기, UI의 PCF radius(0이면 딱딱한 경계, 3이면 아주 부드러움)

| 그림자 켬 | 그림자 끔 |
|---|---|
| ![](final_night.jpg) | ![](final_noshadow_night.jpg) |

---

## Advanced 3. QEM decimation + LOD + normal transfer

**무엇**: 수십만 개 삼각형의 스캔 조각상을 단계별로 줄이고(QEM), 카메라 거리에 따라 다른 단계를 그림(LOD). 줄인 메시에는 원본의 normal을 옮겨 음영을 보존함.

**QEM** (`src/Decimate.cpp`, Garland & Heckbert 1997)
1. 각 면의 평면 방정식으로 4×4 행렬(quadric)을 만들어 꼭짓점에 더함. `v^T Q v` = 점 v에서 원래 주변 면들까지 거리 제곱의 합
2. 모든 모서리에 대해 "두 끝점을 합쳤을 때의 최소 오차"와 그 위치를 계산해 우선순위 큐에 넣음 (위치는 3×3 선형 시스템의 해)
3. 오차가 가장 작은 모서리부터 접음(edge collapse). 접은 뒤 주변 모서리 비용을 다시 계산
4. 안전장치: 면이 뒤집히는 경우와 메시가 꼬이는 경우(link condition)는 건너뜀. 스캔의 구멍 가장자리는 큰 가중치 평면을 더해 모양을 유지

**LOD** (`src/Lod.cpp`, `main.cpp`의 LOD 선택)

| 단계 | 비율 | 사용 |
|---|---|---|
| LOD 0 | 100% | 7m 이내, 감상 모드 |
| LOD 1 | 25% | 7~13m, 그림자 패스 |
| LOD 2 | 5% | 13m 이상 |

- 거리 기준은 UI에서 조절 가능. 결과는 `assets/cache/*.lod`에 저장해 다음 실행부터 재사용

**Normal transfer** (`transferNormals`): 줄인 메시의 각 정점에서 normal 방향 앞뒤로 광선을 쏴서 원본(고폴리) 표면과 만나는 곳의 normal을 가져옴. 원본 BVH를 사용함.
- 정직하게 말하면 **텍스처(normal 맵)로 굽는 것이 아니라 정점 단위로 옮기는 방식**임. 스캔 모델에 UV가 없어서 텍스처 baking은 하지 않았음.

**시연**: `C` 키(큐레이터 모드). 조각상이 LOD 색(초록 0, 노랑 1, 빨강 2)과 와이어프레임으로 보이고, 오른쪽 아래 표에 단계별 삼각형 수가 나옴. 걸어서 다가가면 색이 바뀜. UI에서 LOD를 고정해 비교 가능.

![큐레이터 모드](final_curator.jpg)

| 작품 | LOD0 | LOD1 | LOD2 |
|---|---|---|---|
| Happy Buddha | 98,601 | 24,650 | 4,930 |
| Winged Victory | 186,172 | 46,542 | 9,308 |
| David (head) | 149,466 | 37,366 | 7,472 |
| The Thinker | 50,974 | 12,742 | 2,548 |
| Venus de Milo | 274,243 | 68,559 | 13,712 |
| Lucy | 99,970 | 24,992 | 4,998 |

(Apple M2 Release 빌드 기준 QEM 전체 약 2.8초, 캐시 사용 시 몇 ms)

---

## Advanced 4 (선택). BVH

**무엇**: 삼각형을 상자로 감싸고, 상자를 다시 큰 상자로 감싸는 트리 (`src/BVH.cpp`).

**어떻게**: 가장 긴 축을 기준으로 삼각형 중심의 중앙값에서 반으로 나눔(`std::nth_element`), 잎에는 삼각형 4개. 광선 검사는 상자에 맞을 때만 안으로 내려가고, 가까운 자식을 먼저 검사해 탐색을 빨리 끝냄. 상자 교차는 slab 방법, 삼각형 교차는 Möller–Trumbore.

**쓰는 곳**
- picking: 클릭한 화면 좌표의 광선을 각 조각상의 모델 좌표로 옮겨 검사 (`main.cpp`의 `pickExhibit`)
- normal transfer: 정점마다 광선 2개

---

## Advanced 5 (선택). SSAO

**무엇**: 벽과 바닥이 만나는 구석, 받침대와 벤치 밑, 조각의 주름처럼 빛이 잘 들어가지 않는 곳을 어둡게 해서 입체감을 줌.

**어떻게** (`src/Ssao.cpp`, `assets/shaders/gbuffer.*`, `ssao.frag`, `blur.frag`)
1. **geometry 패스**: 장면을 한 번 더 그려서 픽셀마다 view 공간 normal과 깊이를 저장 (화면 절반 해상도)
2. **차폐 계산**: 픽셀 위치에서 normal 쪽 반구 안에 16개 점을 뽑음(중심 근처에 더 많이). 각 점을 화면에 투영해서 그 자리의 실제 표면이 점보다 카메라에 가까우면 "가려진 점". 가려진 비율이 차폐. 너무 멀리 떨어진 물체는 무시(range check)
3. **노이즈 제거**: 픽셀마다 샘플 방향을 무작위로 돌려 줄무늬 대신 잔 노이즈로 만들고, 4×4 평균으로 지움. 깊이 차이가 큰 이웃은 덜 섞어 물체 경계가 번지지 않게 함
4. **적용**: 장면 셰이더에서 간접광(ambient)과 천장 점광원에 곱함. 스포트라이트와 방향광은 그림자 맵이 처리하므로 곱하지 않음

**시연**: `O` 키로 켜고 끄기, `M` 키로 "SSAO only" 보기, UI에서 반경과 세기 조절

| SSAO 결과만 보기 | SSAO 끔 |
|---|---|
| ![](final_ssao.jpg) | ![](final_nossao.jpg) |

---

## 전시장 디자인

실제 미술관처럼 보이도록 재질, 조명 기구, 소품을 정리함. 외부 asset 없이 모두 코드로 만듦.

| 요소 | 구현 | 코드 |
|---|---|---|
| 오크 마루 | 판재 폭 18cm, 줄마다 이음매를 엇갈리고 판재마다 색을 조금씩 다르게. 나뭇결은 판재 방향으로 길게 늘린 노이즈로 sin 무늬를 비틀어 만듦 | `ProceduralTex::woodPlanks` |
| 포인트 벽 | 중앙 뒤쪽 벽만 짙은 버건디. 흰 대리석 다비드와 금색 부처상이 돋보임 | `accentMesh` |
| 전시 타이틀 패널 | 포인트 벽 위쪽(높이 3.75m)에 4.8m × 1.0m 차콜색 패널. 금색 세리프 "THE SCULPTURE HALL"과 금색 선, 부제 "SIX MASTERPIECES IN GOLD, BRONZE, MARBLE AND PLASTER". 입구에 들어서면 정면에 가장 먼저 보임. 글자는 시스템 글꼴을 stb_truetype으로 래스터화해 텍스처로 만들고, 재질의 emissive를 0.35로 줘서 밤 모드에서도 읽힘 | `ProceduralTex::titlePanel`, `titleMesh` |
| 입구 | 앞쪽 벽에 문 구멍, 문틀, 조명이 없는 복도 | `main.cpp` 전시홀 부분 |
| 받침대(플린스) | 본체가 6cm 떠 있고 아래는 안으로 들어간 어두운 줄눈. 입구 쪽 면에 청동 명판 | `plinthBody`, `plinthReveal`, `plaqueMesh` |
| 명판 글자 | 작품명(괄호 부분은 빼고 대문자)을 청동 바탕에 금색 테두리와 금색 글자로 그린 텍스처. 한 줄에 너무 작아지는 긴 이름은 가운데 공백에서 두 줄로 나눔. 6개 명판 모두 입구 쪽(+z) 면에 붙어 들어오면서 모든 작품명이 보임 | `ProceduralTex::plaqueText`, `plaqueTextMat` |
| 조명 기구 | 천장 레일 2줄에 원통형 스포트 기구. 기구는 빛 방향으로 겨눠져 있고 렌즈가 발광함. 빛 색은 3000K 정도의 따뜻한 색 | `alignY`, `railMesh`, `canMesh`, `lensMesh` |
| 천창 패널 | 천장 점광원 위치에 발광 패널 | `panelMesh` |
| 소품 | 관람용 벤치 2개, 중앙 작품 둘레의 황동 차단봉 4개와 처진 벨벳 로프(포물선 경로를 따라 만든 관) | `Primitives::tube`, `benchSeat` |
| 이름표 | 작품에 6m 안으로 다가가면 작품 위에 이름과 작가가 서서히 나타남 (3D 위치를 화면 좌표로 투영해 ImGui로 그림) | `UI.cpp`의 `drawLabels` |
| 충돌 | 벤치와 차단봉 둘레도 지나갈 수 없음 | `obstacles` |

| 입구 | 조명 레일과 천창 | 이름표 |
|---|---|---|
| ![](final_entrance.jpg) | ![](final_ceiling.jpg) | ![](final_labels.jpg) |

| 전시 타이틀 패널 | 포인트 벽과 다비드 두상 | 작품명 명판 |
|---|---|---|
| ![](final_title.jpg) | ![](final_david.jpg) | ![](final_plaque.jpg) |

### 글자 텍스처 (명판, 전시 타이틀)

글자 이미지 파일을 쓰지 않고 실행할 때 텍스처를 직접 만듦.

1. 시스템 글꼴(.ttf)을 메모리로 읽음. 없으면 빈 벡터를 돌려주고 글자 없는 판으로 그림
2. stb_truetype(`imstb_truetype.h`, Dear ImGui에 포함)으로 글자마다 alpha 비트맵을 만들고, 배경 위에 글자 색으로 alpha blend
3. 줄 너비를 재서 가운데 정렬. 패널보다 넓으면 글자 크기를 줄여 맞춤 (타이틀은 글자 간격을 넓혀 간판처럼)
4. `Texture::create`는 아래 행부터 올리므로 `(h - 1 - y)` 행에 써서 위아래가 뒤집히지 않게 함
5. 박스 앞면 UV가 미터 단위라 `uvScale = (1/폭, 1/높이)`로 텍스처 한 장이 앞면에 딱 맞게 함

타이틀 패널의 발광은 `scene.frag`에서 모든 조명을 더한 뒤 `color += albedo * uEmissive`로 표면 색을 한 번 더 더하는 방식. 주변을 밝히는 광원은 아니고, 조명이 꺼져도 그 표면만 보이게 함 (스포트 렌즈 12.0, 천창 패널 3.0과 같은 방식).

---

## Basics

| 요구사항 | 구현 | 코드 |
|---|---|---|
| 전시 공간 | 사각형 메시로 바닥·벽·천장 (입구 벽은 문 구멍을 남기고 세 조각). normal = cross(u, v)가 방 안쪽을 향하도록 꼭짓점 순서를 정함. UV를 미터 단위로 두고 재질의 uvScale로 반복 | `Primitives::quad`, `main.cpp` 전시홀 부분 |
| 전시 오브젝트 | OBJ 로더 직접 구현(v/vt/vn, 음수 인덱스, 다각형 분할, 정점 중복 제거), normal이 없으면 면 normal 평균, 높이 기준 정규화. 기둥은 원기둥 프리미티브 | `ObjLoader.cpp`, `Mesh.cpp` |
| 재질과 텍스처 | 전시홀은 절차적 텍스처(오크 마루, 회벽), 조각상은 triplanar 색 텍스처 + normal 맵 | `Texture.cpp`, `scene.frag`의 `triplanarColor/Normal` |
| 조명 | 방향광, 점광원 4개(낮), 스포트라이트 6개(부드러운 원뿔), 거리 제곱 감쇠, 감마 보정 | `scene.frag` |
| 카메라 | 걷기: 수평 이동 + AABB 충돌(받침대·기둥·벤치·차단봉은 가장 짧은 축으로 밀어냄, 벽은 clamp). 감상: 작품 중심을 도는 orbit, 거리를 부드럽게 보간 | `Camera.cpp` |
| 오브젝트 조작 | 클릭 picking, Q/E 회전, Z/X 크기, R 초기화, 자동 회전 | `main.cpp`의 `keyCallback` |
| UI | 메인 패널(조명·렌더링·LOD·작품 목록), 작품 정보 패널(Artist·Date·Location·Material·Description·Scan source를 항목별로 나열), 큐레이터 패널 | `UI.cpp`의 `drawArtworkPanel` |
| 추가 인터랙션 | 조명 모델 3종, 보기 모드(normal, albedo, SSAO), 와이어프레임, 낮/밤 | `scene.frag`, `UI.cpp` |

### Triplanar 텍스처와 normal 맵

스캔 모델은 UV가 없거나 엉망이라 일반 텍스처 매핑을 쓸 수 없음. 대신 **모델 좌표의 x, y, z 세 축 방향으로 텍스처를 투영**하고, 표면이 향한 방향에 따라 섞음(가중치 = |normal|⁴). normal 맵도 세 방향을 각각 읽어서 표면 normal과 합침(whiteout blend). 모델 좌표를 쓰므로 조각상이 회전해도 무늬가 따라 돎.

UI의 Normal maps 체크로 켜고 끌 수 있음 (가까이서 보면 표면의 결이 생김).

### 감상 모드 시나리오

1. 걸어 다니다가 조각상을 클릭 → 테두리가 빛나고 오른쪽에 작품 정보 패널(작가, 제작 연도, 소장처, 재질, 설명, 스캔 출처)
2. 더블클릭 또는 F → 카메라가 작품 앞으로 다가가며 감상 모드 (이 작품은 항상 LOD 0)
3. 오른쪽 드래그로 돌려 보고, 휠로 다가가기, Q/E/Z/X로 작품 돌리기·크기 조절
4. 패널의 Material에서 metallic·roughness를 바꿔 "같은 조각이 금이면? 석고면?" 비교
5. N으로 밤 모드 → 스포트라이트와 그림자만 남음
6. Esc로 원래 자리로 돌아옴

![감상 모드](final_view.jpg)
