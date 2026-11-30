#pragma once

#include <GLFW/glfw3.h>
#include <epoxy/gl.h>
#include <glm/glm.hpp>

#include <string>

#include "camera.h"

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
  GLuint quadProgram_    = 0;
  GLuint emptyVAO_       = 0;
  GLuint sceneTexture_   = 0;
  GLuint ssboMesh_       = 0;   // Suzanne SSBO

  int fbW_ = 1280, fbH_ = 800;
  int texW_ = 960,  texH_ = 600;

  bool gridOn_ = true;

  // Compute uniforms (per-frame)
  GLint uCamPos_     = -1;
  GLint uCamRight_   = -1;
  GLint uCamUp_      = -1;
  GLint uCamForward_ = -1;
  GLint uTime_       = -1;
  GLint uGridOn_     = -1;

  // Compute uniforms (set after resize)
  GLint uAspect_  = -1;
  GLint uImageW_  = -1;
  GLint uImageH_  = -1;

  // Quad uniforms (set after resize)
  GLint uTexel_ = -1;

  // Mesh uniforms (set once at load)
  GLint uTriCount_    = -1;
  GLint uMeshCenter_  = -1;
  GLint uMeshRadius_  = -1;
  int   meshTriCount_ = 0;

  void initGL();
  void loadMesh();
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
