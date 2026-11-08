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

(모델을 추가할 때마다 작성)

| 작품 | 파일 | 출처 URL | 라이선스 | 수정 사항 |
|---|---|---|---|---|
| | | | | |

## 텍스처

현재 바닥(대리석 타일), 벽(회벽), 천장 텍스처는 `src/Texture.cpp`에서 절차적으로 생성하며 외부 asset을 사용하지 않음.

## 생성형 AI 사용 내역

- 프로젝트 초기 코드 골격(CMake 설정, 카메라, 셰이더, 메시, OBJ 로더, 절차적 텍스처, 조명 셰이더, ImGui 패널)을 Claude(Anthropic)의 도움으로 작성함.
