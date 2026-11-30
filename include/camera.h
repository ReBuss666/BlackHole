#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

// Orbit camera around the black hole at the origin (Y is up).
struct OrbitCamera {
    glm::vec3 target{0.0f};

    float radius = 13.0f;
    float minRadius = 3.0f;
    float maxRadius = 60.0f;

    float azimuth = 0.65f;    // radians around +Y, free
    float elevation = 1.38f;  // radians from +Y: 0 = top pole, π = bottom pole

    float orbitSpeed = 0.0055f;
    float zoomSpeed = 1.2f;

    bool dragging = false;
    double lastX = 0.0;
    double lastY = 0.0;

    glm::vec3 position() const {
        // Full-sphere orbit: elevation ∈ (0, π), no pole lock.
        const float e = glm::clamp(elevation, 0.001f, 3.1406f);
        return glm::vec3(radius * std::sin(e) * std::cos(azimuth),
                         radius * std::cos(e),
                         radius * std::sin(e) * std::sin(azimuth));
    }

    void reset() {
        radius = 13.0f;
        azimuth = 0.65f;
        elevation = 1.38f;
    }

    void beginDrag(double x, double y) {
        dragging = true;
        lastX = x;
        lastY = y;
    }

    void endDrag() {
        dragging = false;
    }

    void drag(double x, double y) {
        if (!dragging) {
            return;
        }
        const float dx = static_cast<float>(x - lastX);
        const float dy = static_cast<float>(y - lastY);
        lastX = x;
        lastY = y;

        azimuth += dx * orbitSpeed;
        elevation -= dy * orbitSpeed;
        elevation = glm::clamp(elevation, 0.001f, 3.1406f);
    }

    void zoom(double yoffset) {
        radius -= static_cast<float>(yoffset) * zoomSpeed;
        radius = glm::clamp(radius, minRadius, maxRadius);
    }
};
