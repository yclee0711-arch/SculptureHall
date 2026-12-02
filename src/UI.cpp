// ImGui 패널: 메인 설정, 작품 정보, 큐레이터 통계
#include <imgui.h>
#include "Scene.h"

namespace {
const char* LIGHTING_MODELS[] = {"PBR (Cook-Torrance)", "Blinn-Phong", "Toon"};
const char* VIEW_MODES[] = {"Lit", "Normals", "Albedo only"};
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
        ImGui::BulletText("T: tone mapping, C: curator mode");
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
        ImGui::Combo("View", &r.viewMode, VIEW_MODES, 3);
        ImGui::Checkbox("Wireframe", &r.wireframe);
        ImGui::SameLine();
        ImGui::Checkbox("Normal maps", &r.normalMaps);
        ImGui::Checkbox("Shadows", &r.shadows);
        ImGui::SameLine();
        ImGui::SliderInt("PCF radius", &r.pcfRadius, 0, 3);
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

    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.5f, 1.0f), "%s", e.name.c_str());
    ImGui::Text("%s, %s", e.info.artist.c_str(), e.info.year.c_str());
    ImGui::TextDisabled("%s", e.info.origin.c_str());
    ImGui::Separator();
    ImGui::TextWrapped("%s", e.info.description.c_str());
    ImGui::Spacing();
    ImGui::Text("Material: %s", e.materialName.c_str());
    ImGui::TextDisabled("Scan: %s", e.info.scanSource.c_str());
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
