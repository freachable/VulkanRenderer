#include "Camera.hpp"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace
{
	constexpr glm::vec3 worldUp { 0.0f, 0.0f, 1.0f };
	constexpr float mouseSensitivity = 0.003f; // Radians per pixel.
}

void Camera::update(Window& window, float dt, bool uiWantsMouse)
{
	looking = window.isRightMouseDown() && (looking || !uiWantsMouse);
	window.setCursorCaptured(looking);

	// Always consume the delta, so movement while not looking doesn't pile up.
	glm::vec2 const delta = window.consumeMouseDelta();
	if (!looking)
	{
		return;
	}

	yaw  -= delta.x * mouseSensitivity;
	pitch = glm::clamp(pitch - delta.y * mouseSensitivity, glm::radians(-89.0f), glm::radians(89.0f));

	glm::vec3 const forward = getForward();
	glm::vec3 const right   = glm::normalize(glm::cross(forward, worldUp));

	glm::vec3 move{ 0.0f };

	if (window.isKeyDown(Key::W)) move += forward;
	if (window.isKeyDown(Key::S)) move -= forward;
	if (window.isKeyDown(Key::D)) move += right;
	if (window.isKeyDown(Key::A)) move -= right;
	if (window.isKeyDown(Key::E)) move += worldUp;
	if (window.isKeyDown(Key::Q)) move -= worldUp;

	if (glm::length(move) > 0.0f)
	{
		position += glm::normalize(move) * moveSpeed * dt;
	}
}

glm::mat4 Camera::getView() const
{
	return glm::lookAt(position, position + getForward(), worldUp);
}

glm::mat4 Camera::getProjection(float aspect) const
{
	return glm::perspective(glm::radians(45.0f), aspect, nearPlane, farPlane);
}

void Camera::lookAt(glm::vec3 newPosition, glm::vec3 target)
{
	glm::vec3 const direction = glm::normalize(target - newPosition);

	position = newPosition;
	yaw      = std::atan2(direction.y, direction.x);
	pitch    = glm::clamp(std::asin(direction.z), glm::radians(-89.0f), glm::radians(89.0f));
}

glm::vec3 Camera::getForward() const
{
	return { std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch) };
}
