// ImGui 패널: 메인 설정, 작품 정보, 큐레이터 통계
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>
#include "Scene.h"

namespace {
const char* LIGHTING_MODELS[] = {"PBR (Cook-Torrance)", "Blinn-Phong", "Toon"};
const char* VIEW_MODES[] = {"Lit", "Normals", "Albedo only", "SSAO only"};
const char* TONE_MAPS[] = {"None (clamp)", "Reinhard", "ACES filmic"};
const ImVec4 LOD_COLORS[LOD_COUNT] = {{0.2f, 0.75f, 0.3f, 1}, {0.95f, 0.75f, 0.15f, 1}, {0.9f, 0.25f, 0.2f, 1}};

void viewExhibit(AppState& app, const Exhibit& e, int idx) {
    app.selected = idx;
    app.camera.enterOrbit(e.center(), 1.4f + e.height * e.scale);
}
}  // namespace

void drawMainPanel(AppState& app, ExhibitList& exhibits, std::vector<SpotLight>& spots) {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 640), ImGuiCond_FirstUseEver);
    ImGui::Begin("Sculpture Hall");

    ImGui::Text("%.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
    ImGui::Text("Triangles drawn: %zu", app.trianglesDrawn);
    glm::vec3 p = app.camera.position;
    ImGui::Text("Camera (%.1f, %.1f, %.1f)  %s", p.x, p.y, p.z,
                app.camera.mode == Camera::Mode::Orbit ? "[Viewing]" : "[Walk]");

    if (ImGui::CollapsingHeader("Controls")) {
        ImGui::BulletText("WASD: walk, Shift: run");
        ImGui::BulletText("Right mouse drag: look / orbit");
        ImGui::BulletText("Wheel: zoom (FOV / orbit distance)");
        ImGui::BulletText("Left click: select, double click / F: view");
        ImGui::BulletText("Q/E: rotate, Z/X: scale, R: reset");
        ImGui::BulletText("Esc: leave view / deselect");
        ImGui::BulletText("N: day/night, L: lighting model");
        ImGui::BulletText("M: view mode, P: wireframe, H: shadows");
        ImGui::BulletText("T: tone mapping, O: SSAO, C: curator mode");
        ImGui::BulletText("F1: toggle UI, F12: screenshot");
    }

    if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
        int mode = app.lighting.night ? 1 : 0;
        if (ImGui::RadioButton("Day", mode == 0)) app.lighting.applyDay();
        ImGui::SameLine();
        if (ImGui::RadioButton("Night (spotlights only)", mode == 1)) app.lighting.applyNight();
        ImGui::ColorEdit3("Ambient", &app.lighting.ambient.x);
        ImGui::Checkbox("Directional light", &app.lighting.dirEnabled);
        ImGui::SliderFloat("Dir intensity", &app.lighting.dirIntensity, 0.0f, 6.0f);
        ImGui::SliderFloat3("Dir direction", &app.lighting.dirDirection.x, -1.0f, 1.0f);
        ImGui::Checkbox("Ceiling point lights", &app.lighting.pointsEnabled);
        ImGui::SliderFloat("Point intensity", &app.lighting.pointIntensity, 0.0f, 150.0f);
        ImGui::SliderFloat("Spotlight master", &app.lighting.spotMaster, 0.0f, 3.0f);
        if (ImGui::TreeNode("Spotlights")) {
            for (size_t i = 0; i < spots.size(); ++i) {
                ImGui::PushID((int)i);
                ImGui::Checkbox(exhibits[i]->name.c_str(), &spots[i].enabled);
                ImGui::SliderFloat("Intensity", &spots[i].intensity, 0.0f, 1200.0f);
                ImGui::ColorEdit3("Color", &spots[i].color.x);
                ImGui::SliderFloat("Inner", &spots[i].innerDeg, 2.0f, spots[i].outerDeg);
                ImGui::SliderFloat("Outer", &spots[i].outerDeg, spots[i].innerDeg, 45.0f);
                ImGui::Separator();
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }

    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
        RenderSettings& r = app.render;
        ImGui::Combo("Lighting model", &r.lightingModel, LIGHTING_MODELS, 3);
        ImGui::Combo("View", &r.viewMode, VIEW_MODES, 4);
        ImGui::Checkbox("Wireframe", &r.wireframe);
        ImGui::SameLine();
        ImGui::Checkbox("Normal maps", &r.normalMaps);
        ImGui::Checkbox("Shadows", &r.shadows);
        ImGui::SameLine();
        ImGui::SliderInt("PCF radius", &r.pcfRadius, 0, 3);
        ImGui::Checkbox("SSAO", &r.ssao);
        ImGui::SameLine();
        ImGui::Checkbox("Name labels", &r.labels);
        ImGui::SliderFloat("SSAO radius", &r.ssaoRadius, 0.1f, 1.5f, "%.2f m");
        ImGui::SliderFloat("SSAO strength", &r.ssaoStrength, 0.0f, 1.0f);
        ImGui::Combo("Tone mapping", &r.toneMap, TONE_MAPS, 3);
        ImGui::SliderFloat("Exposure", &r.exposure, 0.1f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Walk speed", &app.camera.speed, 1.0f, 8.0f);
        if (ImGui::Button("Screenshot (F12)")) app.screenshotRequested = true;
    }

    if (ImGui::CollapsingHeader("Geometry / LOD")) {
        RenderSettings& r = app.render;
        ImGui::Checkbox("Curator mode (C)", &r.curatorMode);
        const char* lodModes[] = {"Auto (distance)", "LOD 0 (original)", "LOD 1 (25%)", "LOD 2 (5%)"};
        int lodSel = r.forcedLod + 1;
        if (ImGui::Combo("LOD", &lodSel, lodModes, 4)) r.forcedLod = lodSel - 1;
        ImGui::SliderFloat("LOD1 distance", &r.lodDistance1, 2.0f, 15.0f);
        ImGui::SliderFloat("LOD2 distance", &r.lodDistance2, r.lodDistance1, 25.0f);
    }

    if (ImGui::CollapsingHeader("Exhibits", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (size_t i = 0; i < exhibits.size(); ++i) {
            Exhibit& e = *exhibits[i];
            ImGui::PushID((int)i);
            if (ImGui::Selectable(e.name.c_str(), app.selected == (int)i, 0, ImVec2(220, 0))) app.selected = (int)i;
            ImGui::SameLine(240);
            if (ImGui::SmallButton("View")) viewExhibit(app, e, (int)i);
            ImGui::PopID();
        }
    }
    ImGui::End();
}

void drawArtworkPanel(AppState& app, ExhibitList& exhibits) {
    if (app.selected < 0 || app.selected >= (int)exhibits.size()) return;
    Exhibit& e = *exhibits[app.selected];
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 392, 12), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_Always);
    ImGui::Begin("Artwork", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);

    // 클릭한 작품의 정보를 항목별로 나열 (작가 / 제작 연도 / 소장처 / 전시 재질 / 설명 / 스캔 출처)
    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.5f, 1.0f), "%s", e.name.c_str());
    ImGui::Separator();
    ImGui::PushTextWrapPos(0.0f);
    auto field = [](const char* label, const std::string& value) {
        ImGui::TextColored(ImVec4(0.75f, 0.75f, 0.75f, 1.0f), "%s:", label);
        ImGui::SameLine();
        ImGui::TextUnformatted(value.c_str());
    };
    field("Artist", e.info.artist);
    field("Date", e.info.year);
    field("Location", e.info.origin);
    field("Material", e.materialName);
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.75f, 0.75f, 0.75f, 1.0f), "Description:");
    ImGui::TextUnformatted(e.info.description.c_str());
    ImGui::Spacing();
    field("Scan source", e.info.scanSource);
    ImGui::PopTextWrapPos();
    ImGui::TextDisabled("Triangles: %zu (now drawing LOD %d)", e.lodTriangles[e.currentLod], e.currentLod);

    ImGui::Separator();
    bool viewing = app.camera.mode == Camera::Mode::Orbit;
    if (ImGui::Button(viewing ? "Back to walking (Esc)" : "View this artwork (F)")) {
        if (viewing) app.camera.exitOrbit();
        else viewExhibit(app, e, app.selected);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset (R)")) { e.rotationDeg = 0.0f; e.scale = 1.0f; }

    ImGui::SliderFloat("Rotation", &e.rotationDeg, 0.0f, 360.0f, "%.0f deg");
    ImGui::SliderFloat("Scale", &e.scale, 0.5f, 1.6f);
    ImGui::Checkbox("Auto rotate", &e.autoRotate);

    if (ImGui::TreeNode("Material (PBR)")) {
        Material& m = e.material;
        ImGui::ColorEdit3("Tint", &m.albedo.x);
        ImGui::SliderFloat("Metallic", &m.metallic, 0.0f, 1.0f);
        ImGui::SliderFloat("Roughness", &m.roughness, 0.04f, 1.0f);
        ImGui::SliderFloat("Texture scale", &m.triScale, 0.1f, 4.0f);
        ImGui::SliderFloat("Normal strength", &m.normalStrength, 0.0f, 2.0f);
        ImGui::TreePop();
    }
    ImGui::End();
}

void drawCuratorPanel(AppState& app, ExhibitList& exhibits) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 612, io.DisplaySize.y - 240), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(600, 228), ImGuiCond_FirstUseEver);
    ImGui::Begin("Curator mode: QEM decimation + LOD");

    for (int l = 0; l < LOD_COUNT; ++l) {
        ImGui::TextColored(LOD_COLORS[l], "LOD %d", l);
        ImGui::SameLine();
        ImGui::Text(l == 0 ? "original" : l == 1 ? "25%%" : "5%%");
        if (l + 1 < LOD_COUNT) ImGui::SameLine(0, 24);
    }
    ImGui::SameLine(0, 24);
    ImGui::Text("| drawn %zu tris", app.trianglesDrawn);

    if (ImGui::BeginTable("lods", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Artwork");
        ImGui::TableSetupColumn("LOD0");
        ImGui::TableSetupColumn("LOD1");
        ImGui::TableSetupColumn("LOD2");
        ImGui::TableSetupColumn("Now");
        ImGui::TableSetupColumn("QEM build");
        ImGui::TableHeadersRow();
        for (auto& ep : exhibits) {
            const Exhibit& e = *ep;
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(e.name.c_str());
            for (int l = 0; l < LOD_COUNT; ++l) {
                ImGui::TableNextColumn();
                ImGui::Text("%zu", e.lodTriangles[l]);
            }
            ImGui::TableNextColumn(); ImGui::TextColored(LOD_COLORS[e.currentLod], "LOD %d", e.currentLod);
            ImGui::TableNextColumn();
            if (e.lodFromCache) ImGui::TextDisabled("cached");
            else ImGui::Text("%.0f ms", e.lodBuildMs);
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void drawLabels(AppState& app, ExhibitList& exhibits, const glm::mat4& viewProj) {
    if (!app.render.labels || app.camera.mode == Camera::Mode::Orbit) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();  // 패널보다 아래에 그려짐
    for (size_t i = 0; i < exhibits.size(); ++i) {
        const Exhibit& e = *exhibits[i];
        glm::vec3 anchor(e.floorPos.x, e.pedestalSize.y + e.height * e.scale + 0.2f, e.floorPos.y);
        float dist = glm::length(app.camera.position - anchor);
        // 가까이 다가가면 서서히 나타남 (6m → 4.5m)
        float alpha = glm::clamp((6.0f - dist) / 1.5f, 0.0f, 1.0f);
        if (alpha <= 0.0f) continue;
        glm::vec4 clip = viewProj * glm::vec4(anchor, 1.0f);
        if (clip.w <= 0.1f) continue;  // 카메라 뒤
        glm::vec2 ndc = glm::vec2(clip) / clip.w;
        if (std::abs(ndc.x) > 1.1f || std::abs(ndc.y) > 1.1f) continue;
        ImVec2 pos((ndc.x * 0.5f + 0.5f) * io.DisplaySize.x, (0.5f - ndc.y * 0.5f) * io.DisplaySize.y);

        std::string line2 = e.info.year == "-" ? e.info.artist : e.info.artist + ", " + e.info.year;
        ImVec2 s1 = ImGui::CalcTextSize(e.name.c_str()), s2 = ImGui::CalcTextSize(line2.c_str());
        float w = std::max(s1.x, s2.x) + 20.0f, h = s1.y + s2.y + 14.0f;
        ImVec2 tl(pos.x - w * 0.5f, pos.y - h), br(pos.x + w * 0.5f, pos.y);
        int a = (int)(alpha * 255);
        dl->AddRectFilled(tl, br, IM_COL32(16, 14, 12, a * 200 / 255), 4.0f);
        dl->AddLine(ImVec2(tl.x + 8, br.y - s2.y - 9), ImVec2(br.x - 8, br.y - s2.y - 9), IM_COL32(200, 160, 90, a / 2));
        dl->AddText(ImVec2(pos.x - s1.x * 0.5f, tl.y + 5), IM_COL32(255, 220, 160, a), e.name.c_str());
        dl->AddText(ImVec2(pos.x - s2.x * 0.5f, br.y - s2.y - 5), IM_COL32(220, 220, 220, a), line2.c_str());
    }
}
