#include "engine.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#ifndef BLACKHOLE_SHADER_DIR
#define BLACKHOLE_SHADER_DIR "shaders"
#endif

namespace {

constexpr int kInitialWidth = 1280;
constexpr int kInitialHeight = 800;
constexpr float kFovDegrees = 60.0f;
constexpr float kRenderScale = 0.75f;
constexpr int kSkyCubeSize = 1536;

constexpr float kDiskInner = 2.3f;
constexpr float kDiskOuter = 6.0f;
constexpr float kGridSpacing = 1.0f;
constexpr float kGridExtent = 16.0f;
constexpr float kGridHeight = 2.0f * std::sqrt(kGridExtent - 1.0f);
constexpr float kExposure = 1.0f;

} // namespace

Engine::Engine() {
    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("Failed to initialize GLFW");
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    window_ = glfwCreateWindow(kInitialWidth, kInitialHeight, "Black Hole",
                               nullptr, nullptr);
    if (window_ == nullptr) {
        glfwTerminate();
        throw std::runtime_error("Failed to create an OpenGL 4.3 window");
    }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    fbW_ = kInitialWidth;
    fbH_ = kInitialHeight;

    initGL();
}

Engine::~Engine() {
    if (skyCubemap_) {
        glDeleteTextures(1, &skyCubemap_);
    }
    if (sceneTexture_) {
        glDeleteTextures(1, &sceneTexture_);
    }
    if (emptyVAO_) {
        glDeleteVertexArrays(1, &emptyVAO_);
    }
    if (computeProgram_) {
        glDeleteProgram(computeProgram_);
    }
    if (quadProgram_) {
        glDeleteProgram(quadProgram_);
    }
    if (window_) {
        glfwDestroyWindow(window_);
    }
    glfwTerminate();
}

std::string Engine::readFile(const std::string &path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Could not open shader: " + path);
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

GLuint Engine::compileShader(const std::string &path, GLenum type) {
    const std::string source = readFile(path);
    const GLuint shader = glCreateShader(type);
    const char *src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(len > 1 ? len : 1), '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader compile error (" + path + "):\n" + log);
    }
    return shader;
}

GLuint Engine::linkProgram(GLuint vs, GLuint fs) {
    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    if (fs != 0) {
        glAttachShader(program, fs);
    }
    glLinkProgram(program);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(len > 1 ? len : 1), '\0');
        glGetProgramInfoLog(program, len, nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error("Program link error:\n" + log);
    }
    return program;
}

GLuint Engine::loadGraphicsProgram(const std::string &vsPath,
                                   const std::string &fsPath) {
    const GLuint vs = compileShader(vsPath, GL_VERTEX_SHADER);
    GLuint fs = 0;
    try {
        fs = compileShader(fsPath, GL_FRAGMENT_SHADER);
    } catch (...) {
        glDeleteShader(vs);
        throw;
    }
    const GLuint program = linkProgram(vs, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

GLuint Engine::loadComputeProgram(const std::string &path) {
    const GLuint cs = compileShader(path, GL_COMPUTE_SHADER);
    const GLuint program = linkProgram(cs, 0);
    glDeleteShader(cs);
    return program;
}

void Engine::bakeSkyCubemap() {
    glGenTextures(1, &skyCubemap_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCubemap_);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    for (int face = 0; face < 6; ++face) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA16F,
                     kSkyCubeSize, kSkyCubeSize, 0, GL_RGBA, GL_FLOAT, nullptr);
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    const std::string dir = BLACKHOLE_SHADER_DIR;
    const GLuint skyProgram = loadComputeProgram(dir + "/sky.comp");
    const GLint uFace = glGetUniformLocation(skyProgram, "uFace");
    const GLint uSize = glGetUniformLocation(skyProgram, "uSize");

    glUseProgram(skyProgram);
    glUniform1i(uSize, kSkyCubeSize);

    const GLuint groups = static_cast<GLuint>((kSkyCubeSize + 7) / 8);
    for (int face = 0; face < 6; ++face) {
        glBindImageTexture(0, skyCubemap_, 0, GL_FALSE, face, GL_WRITE_ONLY,
                           GL_RGBA16F);
        glUniform1i(uFace, face);
        glDispatchCompute(groups, groups, 1);
    }

    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT |
                    GL_TEXTURE_FETCH_BARRIER_BIT);
    glUseProgram(0);
    glDeleteProgram(skyProgram);
}

void Engine::initGL() {
    std::cout << "OpenGL " << reinterpret_cast<const char *>(glGetString(GL_VERSION))
              << " | " << reinterpret_cast<const char *>(glGetString(GL_RENDERER))
              << '\n';

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    bakeSkyCubemap();

    const std::string dir = BLACKHOLE_SHADER_DIR;
    computeProgram_ = loadComputeProgram(dir + "/geodesic.comp");
    quadProgram_ = loadGraphicsProgram(dir + "/fullscreen.vert", dir + "/quad.frag");

    uCamPos_ = glGetUniformLocation(computeProgram_, "uCamPos");
    uCamRight_ = glGetUniformLocation(computeProgram_, "uCamRight");
    uCamUp_ = glGetUniformLocation(computeProgram_, "uCamUp");
    uCamForward_ = glGetUniformLocation(computeProgram_, "uCamForward");
    uAspect_ = glGetUniformLocation(computeProgram_, "uAspect");
    uTime_ = glGetUniformLocation(computeProgram_, "uTime");
    uImageW_ = glGetUniformLocation(computeProgram_, "uImageW");
    uImageH_ = glGetUniformLocation(computeProgram_, "uImageH");
    uGridOn_ = glGetUniformLocation(computeProgram_, "uGridOn");

    glUseProgram(computeProgram_);
    glUniform1f(glGetUniformLocation(computeProgram_, "uTanHalfFov"),
                std::tan(glm::radians(kFovDegrees) * 0.5f));
    glUniform1f(glGetUniformLocation(computeProgram_, "uDiskR1"), kDiskInner);
    glUniform1f(glGetUniformLocation(computeProgram_, "uDiskR2"), kDiskOuter);
    glUniform1f(glGetUniformLocation(computeProgram_, "uGridSpacing"), kGridSpacing);
    glUniform1f(glGetUniformLocation(computeProgram_, "uGridExtent"), kGridExtent);
    glUniform1f(glGetUniformLocation(computeProgram_, "uGridHeight"), kGridHeight);
    glUniform1i(glGetUniformLocation(computeProgram_, "uSkyCube"), 1);

    uTexel_ = glGetUniformLocation(quadProgram_, "uTexel");
    glUseProgram(quadProgram_);
    glUniform1i(glGetUniformLocation(quadProgram_, "uScene"), 0);
    glUniform1f(glGetUniformLocation(quadProgram_, "uExposure"), kExposure);
    glUseProgram(0);

    glGenVertexArrays(1, &emptyVAO_);

    glGenTextures(1, &sceneTexture_);
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texW_ = std::max(320, static_cast<int>(fbW_ * kRenderScale));
    texH_ = std::max(200, static_cast<int>(std::lround(
                               static_cast<double>(texW_) * fbH_ / fbW_)));
    resizeSceneTexture(texW_, texH_);
}

void Engine::resizeSceneTexture(int w, int h) {
    texW_ = w;
    texH_ = h;
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA,
                 GL_FLOAT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);

    glUseProgram(computeProgram_);
    glUniform1f(uAspect_, static_cast<float>(texW_) / static_cast<float>(texH_));
    glUniform1i(uImageW_, texW_);
    glUniform1i(uImageH_, texH_);

    glUseProgram(quadProgram_);
    glUniform2f(uTexel_, 1.0f / static_cast<float>(texW_),
                1.0f / static_cast<float>(texH_));
    glUseProgram(0);
}

void Engine::dispatch(const OrbitCamera &cam, float time) {
    const glm::vec3 camPos = cam.position();
    const glm::vec3 fwd = glm::normalize(cam.target - camPos);
    const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, worldUp));
    const glm::vec3 up = glm::cross(right, fwd);

    glUseProgram(computeProgram_);

    glUniform3fv(uCamPos_, 1, glm::value_ptr(camPos));
    glUniform3fv(uCamRight_, 1, glm::value_ptr(right));
    glUniform3fv(uCamUp_, 1, glm::value_ptr(up));
    glUniform3fv(uCamForward_, 1, glm::value_ptr(fwd));
    glUniform1f(uTime_, time);
    glUniform1i(uGridOn_, gridOn_ ? 1 : 0);

    glBindImageTexture(0, sceneTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY,
                       GL_RGBA16F);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCubemap_);

    const GLuint groupsX = static_cast<GLuint>((texW_ + 7) / 8);
    const GLuint groupsY = static_cast<GLuint>((texH_ + 7) / 8);
    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT |
                    GL_TEXTURE_FETCH_BARRIER_BIT);
}

void Engine::drawComposite() {
    glUseProgram(quadProgram_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);

    glBindVertexArray(emptyVAO_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void Engine::render(const OrbitCamera &cam, float time) {
    int w = 0;
    int h = 0;
    glfwGetFramebufferSize(window_, &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }

    if (w != fbW_ || h != fbH_) {
        fbW_ = w;
        fbH_ = h;

        const int newW = std::max(320, static_cast<int>(w * kRenderScale));
        const int newH = std::max(200, static_cast<int>(std::lround(
                                        static_cast<double>(newW) * h / w)));
        if (newW != texW_ || newH != texH_) {
            resizeSceneTexture(newW, newH);
        }
    }

    glViewport(0, 0, fbW_, fbH_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    dispatch(cam, time);
    drawComposite();
}

bool Engine::shouldClose() const {
    return glfwWindowShouldClose(window_) == GLFW_TRUE;
}

void Engine::swapAndPoll() {
    glfwSwapBuffers(window_);
    glfwPollEvents();
}
