#pragma once

#include <epoxy/gl.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>

#include <string>

#include "camera.h"

// GPU renderer: a compute shader traces null geodesics through Schwarzschild
// spacetime (lensed sky, accretion disk, warped grid), then a full-screen
// pass tone-maps the HDR result.
class Engine {
public:
    Engine();
    ~Engine();

    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    GLFWwindow *window() const { return window_; }

    void render(const OrbitCamera &cam, float time);
    void toggleGrid() { gridOn_ = !gridOn_; }
    bool gridOn() const { return gridOn_; }

    bool shouldClose() const;
    void swapAndPoll();

private:
    GLFWwindow *window_ = nullptr;

    GLuint computeProgram_ = 0;
    GLuint quadProgram_ = 0;
    GLuint emptyVAO_ = 0;
    GLuint sceneTexture_ = 0;

    int fbW_ = 1280;
    int fbH_ = 800;
    int texW_ = 960;
    int texH_ = 600;

    bool gridOn_ = true;

    GLint uCamPos_ = -1;
    GLint uCamRight_ = -1;
    GLint uCamUp_ = -1;
    GLint uCamForward_ = -1;
    GLint uTanHalfFov_ = -1;
    GLint uAspect_ = -1;
    GLint uTime_ = -1;
    GLint uDiskR1_ = -1;
    GLint uDiskR2_ = -1;
    GLint uImageW_ = -1;
    GLint uImageH_ = -1;
    GLint uGridOn_ = -1;
    GLint uGridSpacing_ = -1;
    GLint uGridExtent_ = -1;
    GLint uGridHeight_ = -1;

    GLint uScene_ = -1;
    GLint uTexel_ = -1;
    GLint uExposure_ = -1;

    void initGL();
    void resizeSceneTexture(int w, int h);
    void dispatch(const OrbitCamera &cam, float time);
    void drawComposite();

    static std::string readFile(const std::string &path);
    static GLuint compileShader(const std::string &path, GLenum type);
    static GLuint linkProgram(GLuint vs, GLuint fs);
    static GLuint loadGraphicsProgram(const std::string &vsPath,
                                      const std::string &fsPath);
    static GLuint loadComputeProgram(const std::string &path);
};
