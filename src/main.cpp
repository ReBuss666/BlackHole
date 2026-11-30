#include <epoxy/gl.h>
#include <GLFW/glfw3.h>

#include <cmath>
#include <iostream>
#include <string>

#include "camera.h"
#include "engine.h"

namespace {

struct App {
    OrbitCamera camera;
    Engine *engine = nullptr;
    float simTime = 0.0f;
    bool paused = false;
};

void onMouseButton(GLFWwindow *win, int button, int action, int /*mods*/) {
    App *app = static_cast<App *>(glfwGetWindowUserPointer(win));
    if (app == nullptr || button != GLFW_MOUSE_BUTTON_LEFT) {
        return;
    }
    if (action == GLFW_PRESS) {
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(win, &x, &y);
        app->camera.beginDrag(x, y);
    } else if (action == GLFW_RELEASE) {
        app->camera.endDrag();
    }
}

void onCursorPos(GLFWwindow *win, double x, double y) {
    App *app = static_cast<App *>(glfwGetWindowUserPointer(win));
    if (app != nullptr) {
        app->camera.drag(x, y);
    }
}

void onScroll(GLFWwindow *win, double /*xoffset*/, double yoffset) {
    App *app = static_cast<App *>(glfwGetWindowUserPointer(win));
    if (app != nullptr) {
        app->camera.zoom(yoffset);
    }
}

void onKey(GLFWwindow *win, int key, int /*scancode*/, int action,
           int /*mods*/) {
    App *app = static_cast<App *>(glfwGetWindowUserPointer(win));
    if (app == nullptr || action != GLFW_PRESS) {
        return;
    }

    switch (key) {
    case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(win, GLFW_TRUE);
        break;
    case GLFW_KEY_G:
        if (app->engine != nullptr) {
            app->engine->toggleGrid();
        }
        break;
    case GLFW_KEY_SPACE:
        app->paused = !app->paused;
        break;
    case GLFW_KEY_R:
        app->camera.reset();
        break;
    default:
        break;
    }
}

} // namespace

int main() {
    try {
        Engine engine;

        App app;
        app.engine = &engine;

        GLFWwindow *win = engine.window();
        glfwSetWindowUserPointer(win, &app);
        glfwSetMouseButtonCallback(win, onMouseButton);
        glfwSetCursorPosCallback(win, onCursorPos);
        glfwSetScrollCallback(win, onScroll);
        glfwSetKeyCallback(win, onKey);

        glfwSetWindowTitle(
            win,
            "Black Hole | LMB: orbit | scroll: zoom | G: grid | "
            "Space: pause | R: reset | Esc: quit");

        double lastTime = glfwGetTime();
        double fpsTimer = 0.0;
        int fpsFrames = 0;

        while (!engine.shouldClose()) {
            const double now = glfwGetTime();
            const float dt = static_cast<float>(now - lastTime);
            lastTime = now;

            fpsTimer += dt;
            ++fpsFrames;
            if (fpsTimer >= 0.5) {
                const int fps = static_cast<int>(std::lround(fpsFrames / fpsTimer));
                const std::string title =
                    "Black Hole | " + std::to_string(fps) +
                    " FPS | LMB: orbit | scroll: zoom | G: grid | "
                    "Space: pause | R: reset | Esc: quit";
                glfwSetWindowTitle(win, title.c_str());
                fpsTimer = 0.0;
                fpsFrames = 0;
            }

            if (!app.paused) {
                app.simTime += dt;
            }

            engine.render(app.camera, app.simTime);
            engine.swapAndPoll();
        }
    } catch (const std::exception &error) {
        std::cerr << "Black Hole failed: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
