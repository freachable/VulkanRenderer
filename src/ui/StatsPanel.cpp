#include "StatsPanel.hpp"

#include <imgui.h>

void buildStatsPanel(Camera const& camera)
{
	ImGui::SetNextWindowPos({ 10.0f, 10.0f }, ImGuiCond_FirstUseEver);
	ImGui::Begin("Stats", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	float const fps = ImGui::GetIO().Framerate; // Averaged over the last frames.
	ImGui::Text("%.1f FPS (%.2f ms)", fps, 1000.0f / fps);

	glm::vec3 const position = camera.getPosition();
	ImGui::Text("Camera %.1f, %.1f, %.1f", position.x, position.y, position.z);

	ImGui::End();
}
