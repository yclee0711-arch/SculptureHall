#pragma once
#include <string>

// assets 폴더 경로 (끝에 '/' 포함).
// exe 옆에 assets 폴더가 있으면(배포용 zip) 그것을, 없으면 빌드할 때의 소스 폴더(ASSET_DIR)를 씀.
const std::string& assetDir();

inline std::string assetPath(const std::string& rel) { return assetDir() + rel; }
