#include "UiContext.hpp"

#include <stdexcept>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

UiContext::UiContext(Window& window)
{
	IMGUI_CHECKVERSION();
	context = ImGui::CreateContext();

	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr; // Don't write imgui.ini into the working directory.

	ImGui::StyleColorsDark();

	if (!ImGui_ImplGlfw_InitForVulkan(window.getNativeHandle(), true))
	{
		ImGui::DestroyContext(context);
		throw std::runtime_error("failed to initialize the ImGui GLFW backend!");
	}
}

UiContext::~UiContext()
{
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext(context);
}

void UiContext::beginFrame()
{
	// Set by UiRenderer. The Vulkan backend expects its NewFrame before ImGui's, like every backend.
	if (ImGui::GetIO().BackendRendererUserData != nullptr)
	{
		ImGui_ImplVulkan_NewFrame();
	}

	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
}

void UiContext::endFrame()
{
	ImGui::Render();
}

bool UiContext::wantsMouse() const
{
	return ImGui::GetIO().WantCaptureMouse;
}
