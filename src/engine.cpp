// tiny_obj_loader implementation (header-only lib, include before engine.h)
#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

#include "engine.h"

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

#ifndef BLACKHOLE_SHADER_DIR
#define BLACKHOLE_SHADER_DIR "shaders"
#endif
#ifndef BLACKHOLE_ASSET_DIR
#define BLACKHOLE_ASSET_DIR "assets"
#endif

namespace {

constexpr int   kInitialWidth  = 1280;
constexpr int   kInitialHeight = 800;
constexpr float kFovDegrees    = 60.0f;
constexpr float kRenderScale   = 0.75f;

constexpr float kDiskInner   = 2.3f;
constexpr float kDiskOuter   = 6.0f;
constexpr float kGridSpacing = 1.0f;
constexpr float kGridExtent  = 16.0f;
constexpr float kExposure    = 1.0f;

// Suzanne world-space placement
constexpr float     kMeshScale  = 0.9f;
constexpr glm::vec3 kMeshPos    = glm::vec3(7.5f, 0.6f, 0.0f);

} // namespace

// ============================================================
Engine::Engine() {
    if (glfwInit() != GLFW_TRUE)
        throw std::runtime_error("Failed to initialize GLFW");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,       GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE,             GLFW_TRUE);

    window_ = glfwCreateWindow(kInitialWidth, kInitialHeight, "Black Hole",
                               nullptr, nullptr);
    if (!window_) {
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
    if (ssboMesh_)      glDeleteBuffers(1, &ssboMesh_);
    if (sceneTexture_)  glDeleteTextures(1, &sceneTexture_);
    if (emptyVAO_)      glDeleteVertexArrays(1, &emptyVAO_);
    if (computeProgram_) glDeleteProgram(computeProgram_);
    if (quadProgram_)    glDeleteProgram(quadProgram_);
    if (window_)         glfwDestroyWindow(window_);
    glfwTerminate();
}

// ============================================================
// Shader helpers
// ============================================================
std::string Engine::readFile(const std::string &path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("Cannot open: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

GLuint Engine::compileShader(const std::string &path, GLenum type) {
    const std::string src  = readFile(path);
    const char       *csrc = src.c_str();
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &csrc, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(len > 1 ? len : 1, '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader error (" + path + "):\n" + log);
    }
    return shader;
}

GLuint Engine::linkProgram(GLuint vs, GLuint fs) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    if (fs) glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(len > 1 ? len : 1, '\0');
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        glDeleteProgram(prog);
        throw std::runtime_error("Link error:\n" + log);
    }
    return prog;
}

GLuint Engine::loadGraphicsProgram(const std::string &vsPath,
                                   const std::string &fsPath)
{
    GLuint vs = compileShader(vsPath, GL_VERTEX_SHADER);
    GLuint fs = 0;
    try { fs = compileShader(fsPath, GL_FRAGMENT_SHADER); }
    catch (...) { glDeleteShader(vs); throw; }
    GLuint p = linkProgram(vs, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return p;
}

GLuint Engine::loadComputeProgram(const std::string &path) {
    GLuint cs = compileShader(path, GL_COMPUTE_SHADER);
    GLuint p  = linkProgram(cs, 0);
    glDeleteShader(cs);
    return p;
}

// ============================================================
// Mesh loading  (tiny_obj_loader, world-space transform)
// ============================================================
void Engine::loadMesh() {
    tinyobj::ObjReaderConfig cfg;
    cfg.triangulate = true;

    tinyobj::ObjReader reader;
    const std::string assetDir = BLACKHOLE_ASSET_DIR;
    if (!reader.ParseFromFile(assetDir + "/monkey.obj", cfg))
        throw std::runtime_error("loadMesh: " + reader.Error());
    if (!reader.Warning().empty())
        std::cout << "[mesh] " << reader.Warning() << '\n';

    const auto &attrib = reader.GetAttrib();
    const auto &shapes = reader.GetShapes();

    // --- bounding box → centre ---
    glm::vec3 bmin( 1e9f), bmax(-1e9f);
    for (size_t i = 0; i + 2 < attrib.vertices.size(); i += 3) {
        glm::vec3 v(attrib.vertices[i],
                    attrib.vertices[i+1],
                    attrib.vertices[i+2]);
        bmin = glm::min(bmin, v);
        bmax = glm::max(bmax, v);
    }
    const glm::vec3 bbCenter = (bmin + bmax) * 0.5f;
    const glm::vec3 bbHalf   = (bmax - bmin) * 0.5f;

    // Transform:
    //  1. centre  : subtract bbCenter
    //  2. scale   : × kMeshScale
    //  3. rotate  : Ry(-90°)  → face (+Z in model) becomes (-X in world)
    //                 so Suzanne looks toward the black hole at the origin.
    //                 x' = -z,  y' = y,  z' = x
    //  4. translate: + kMeshPos

    auto tPos = [&](glm::vec3 v) -> glm::vec3 {
        v = (v - bbCenter) * kMeshScale;       // centre + scale
        v = glm::vec3(-v.z, v.y, v.x);         // Ry(-90°)
        return v + kMeshPos;
    };

    auto tNrm = [&](glm::vec3 n) -> glm::vec3 {
        // normals: rotation only (uniform scale → no need for transpose-inverse)
        n = glm::vec3(-n.z, n.y, n.x);
        return glm::normalize(n);
    };

    // 6 × vec4 per triangle: v0 v1 v2 n0 n1 n2
    struct TriData { glm::vec4 v0, v1, v2, n0, n1, n2; };
    std::vector<TriData> tris;

    for (const auto &shape : shapes) {
        const auto &mesh = shape.mesh;
        size_t idx = 0;
        for (unsigned char fv : mesh.num_face_vertices) {
            if (fv != 3) { idx += fv; continue; } // skip non-tris (shouldn't happen)

            TriData tri;
            glm::vec4 *verts[3] = { &tri.v0, &tri.v1, &tri.v2 };
            glm::vec4 *norms[3] = { &tri.n0, &tri.n1, &tri.n2 };

            for (int vi = 0; vi < 3; ++vi) {
                const tinyobj::index_t &ind = mesh.indices[idx + vi];

                glm::vec3 p(attrib.vertices[3 * ind.vertex_index + 0],
                            attrib.vertices[3 * ind.vertex_index + 1],
                            attrib.vertices[3 * ind.vertex_index + 2]);
                *verts[vi] = glm::vec4(tPos(p), 0.0f);

                glm::vec3 n(0.0f, 1.0f, 0.0f);
                if (ind.normal_index >= 0)
                    n = glm::vec3(attrib.normals[3 * ind.normal_index + 0],
                                  attrib.normals[3 * ind.normal_index + 1],
                                  attrib.normals[3 * ind.normal_index + 2]);
                *norms[vi] = glm::vec4(tNrm(n), 0.0f);
            }
            tris.push_back(tri);
            idx += 3;
        }
    }

    meshTriCount_ = static_cast<int>(tris.size());
    std::cout << "[mesh] " << meshTriCount_ << " triangles loaded.\n";

    // World-space bounding sphere
    // Centre = kMeshPos (model centre maps there after transform)
    // Radius = longest half-extent × scale + small margin
    const float bbRadius = glm::length(bbHalf) * kMeshScale + 0.1f;

    // Upload SSBO
    glGenBuffers(1, &ssboMesh_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboMesh_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 (GLsizeiptr)(tris.size() * sizeof(TriData)),
                 tris.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssboMesh_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    // Mesh uniforms (set once)
    glUseProgram(computeProgram_);
    glUniform1i (uTriCount_,   meshTriCount_);
    glUniform3fv(uMeshCenter_, 1, glm::value_ptr(kMeshPos));
    glUniform1f (uMeshRadius_, bbRadius);
    glUseProgram(0);

    std::cout << "[mesh] bsphere centre=" << kMeshPos.x << "," << kMeshPos.y
              << "," << kMeshPos.z << "  r=" << bbRadius << '\n';
}

// ============================================================
// GL initialisation
// ============================================================
void Engine::initGL() {
    std::cout << "OpenGL "
              << reinterpret_cast<const char*>(glGetString(GL_VERSION))
              << " | "
              << reinterpret_cast<const char*>(glGetString(GL_RENDERER))
              << '\n';

    const std::string sDir = BLACKHOLE_SHADER_DIR;
    computeProgram_ = loadComputeProgram(sDir + "/geodesic.comp");
    quadProgram_    = loadGraphicsProgram(sDir + "/fullscreen.vert",
                                         sDir + "/quad.frag");

    // --- Cache per-frame compute uniforms ---
    uCamPos_     = glGetUniformLocation(computeProgram_, "uCamPos");
    uCamRight_   = glGetUniformLocation(computeProgram_, "uCamRight");
    uCamUp_      = glGetUniformLocation(computeProgram_, "uCamUp");
    uCamForward_ = glGetUniformLocation(computeProgram_, "uCamForward");
    uTime_       = glGetUniformLocation(computeProgram_, "uTime");
    uGridOn_     = glGetUniformLocation(computeProgram_, "uGridOn");
    uAspect_     = glGetUniformLocation(computeProgram_, "uAspect");
    uImageW_     = glGetUniformLocation(computeProgram_, "uImageW");
    uImageH_     = glGetUniformLocation(computeProgram_, "uImageH");

    // --- Mesh uniform locations ---
    uTriCount_   = glGetUniformLocation(computeProgram_, "uTriCount");
    uMeshCenter_ = glGetUniformLocation(computeProgram_, "uMeshCenter");
    uMeshRadius_ = glGetUniformLocation(computeProgram_, "uMeshRadius");

    // --- Quad uniform location ---
    uTexel_ = glGetUniformLocation(quadProgram_, "uTexel");

    // --- Static compute uniforms (set once) ---
    glUseProgram(computeProgram_);
    glUniform1f(glGetUniformLocation(computeProgram_, "uTanHalfFov"),
                std::tan(glm::radians(kFovDegrees) * 0.5f));
    glUniform1f(glGetUniformLocation(computeProgram_, "uDiskR1"),    kDiskInner);
    glUniform1f(glGetUniformLocation(computeProgram_, "uDiskR2"),    kDiskOuter);
    glUniform1f(glGetUniformLocation(computeProgram_, "uGridSpacing"), kGridSpacing);
    glUniform1f(glGetUniformLocation(computeProgram_, "uGridExtent"), kGridExtent);
    glUniform1i (uTriCount_, 0); // 0 until mesh is loaded

    // --- Static quad uniforms ---
    glUseProgram(quadProgram_);
    glUniform1i(glGetUniformLocation(quadProgram_, "uScene"),    0);
    glUniform1f(glGetUniformLocation(quadProgram_, "uExposure"), kExposure);
    glUseProgram(0);

    // --- VAO + scene texture ---
    glGenVertexArrays(1, &emptyVAO_);

    glGenTextures(1, &sceneTexture_);
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texW_ = std::max(320, static_cast<int>(fbW_ * kRenderScale));
    texH_ = std::max(200, static_cast<int>(
                std::lround(static_cast<double>(texW_) * fbH_ / fbW_)));
    resizeSceneTexture(texW_, texH_);

    // Load Suzanne after shaders are ready
    loadMesh();
}

// ============================================================
void Engine::resizeSceneTexture(int w, int h) {
    texW_ = w;  texH_ = h;
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);

    glUseProgram(computeProgram_);
    glUniform1f(uAspect_,  static_cast<float>(w) / static_cast<float>(h));
    glUniform1i(uImageW_,  w);
    glUniform1i(uImageH_,  h);

    glUseProgram(quadProgram_);
    glUniform2f(uTexel_, 1.0f / w, 1.0f / h);
    glUseProgram(0);
}

// ============================================================
void Engine::dispatch(const OrbitCamera &cam, float time) {
    const glm::vec3 camPos = cam.position();
    const glm::vec3 fwd    = glm::normalize(cam.target - camPos);
    const glm::vec3 right  = glm::normalize(glm::cross(fwd, glm::vec3(0,1,0)));
    const glm::vec3 up     = glm::cross(right, fwd);

    glUseProgram(computeProgram_);
    glUniform3fv(uCamPos_,     1, glm::value_ptr(camPos));
    glUniform3fv(uCamRight_,   1, glm::value_ptr(right));
    glUniform3fv(uCamUp_,      1, glm::value_ptr(up));
    glUniform3fv(uCamForward_, 1, glm::value_ptr(fwd));
    glUniform1f (uTime_,  time);
    glUniform1i (uGridOn_, gridOn_ ? 1 : 0);

    glBindImageTexture(0, sceneTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    const GLuint gx = static_cast<GLuint>((texW_ + 7) / 8);
    const GLuint gy = static_cast<GLuint>((texH_ + 7) / 8);
    glDispatchCompute(gx, gy, 1);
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
    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);
    if (w <= 0 || h <= 0) return;

    if (w != fbW_ || h != fbH_) {
        fbW_ = w;  fbH_ = h;
        const int nw = std::max(320, static_cast<int>(w * kRenderScale));
        const int nh = std::max(200, static_cast<int>(
                           std::lround(static_cast<double>(nw) * h / w)));
        if (nw != texW_ || nh != texH_)
            resizeSceneTexture(nw, nh);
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
