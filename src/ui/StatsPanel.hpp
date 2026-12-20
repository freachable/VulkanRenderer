#pragma once

#include "scene/Camera.hpp"

// A small window with the frame rate and the camera position.
// Call between UiContext::beginFrame() and endFrame().
void buildStatsPanel(Camera const& camera);
