#pragma once

#include "platform/Window.hpp"

struct ImGuiContext;

// Owns the Dear ImGui context and its GLFW input backend. ImGui keeps one current context per
// process, so there is one UiContext. Build widgets between beginFrame() and endFrame() with the
// ImGui API; the UiRenderer feature draws what endFrame() built in the renderer's overlay phase.
// Must be created before the Renderer and outlive it.
class UiContext
{
public:
	// Installs ImGui's GLFW callbacks; they chain to the ones the window already set.
	explicit UiContext(Window& window);
	~UiContext();

	// ImGui's context is global state, so the object stays put.
	UiContext(UiContext const&) = delete;
	UiContext& operator=(UiContext const&) = delete;
	UiContext(UiContext&&) = delete;
	UiContext& operator=(UiContext&&) = delete;

	// Starts a UI frame: reads the input since the last frame.
	void beginFrame();

	// Ends the UI frame and builds its draw data. Call it every frame, also when the frame is not
	// rendered: ImGui needs one end per begin.
	void endFrame();

	// True while the mouse is over a UI window, or drags something that started on one.
	// Updated by beginFrame().
	bool wantsMouse() const;

	// Turns ImGui's mouse input off or on, from the next beginFrame(). Off while the camera has the
	// cursor captured: the hidden cursor still moves and would otherwise hover and click widgets.
	void setMouseEnabled(bool enabled);

private:
	ImGuiContext* context = nullptr;
};
