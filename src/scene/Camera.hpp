#pragma once

#include "platform/Window.hpp"

#include <glm/glm.hpp>

// Free-fly camera: hold the right mouse button to look around, and move with WASD (Q/E for down/up).
// The world is Z-up.
class Camera
{
public:
	// A right click starts looking only if uiWantsMouse is false (the click is not meant for the UI);
	// looking then goes on while the button is held.
	void update(Window& window, float dt, bool uiWantsMouse = false);

	glm::mat4 getView() const;
	glm::mat4 getProjection(float aspect) const;
	glm::vec3 getPosition() const { return position; }

	// True while the right button turns the camera; the cursor is captured then.
	bool isLooking() const { return looking; }

	// Start pose, speed and clip planes for the scene (Application fits them to the map).
	// The defaults below fit a scene of a few units around the origin.
	void lookAt(glm::vec3 newPosition, glm::vec3 target);
	void setMoveSpeed(float unitsPerSecond) { moveSpeed = unitsPerSecond; }
	void setClipRange(float nearDistance, float farDistance) { nearPlane = nearDistance; farPlane = farDistance; }

private:
	glm::vec3 getForward() const;

	glm::vec3 position{ 2.0f, 2.0f, 2.0f };
	float yaw   = glm::radians(-135.0f); // Around +Z; 0 looks along +X.
	float pitch = glm::radians(-35.0f);  // Positive looks up.
	bool looking = false;                // Right button held, and the click was not meant for the UI.

	float moveSpeed = 2.0f;   // Units per second.
	float nearPlane = 0.1f;
	float farPlane  = 100.0f;
};
