#include "gles3_renderer.h"
#include "cyberpunk_visual_preset.h"
#include "pbr_pipeline.h"
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace misfits {

namespace {

const char* kVertexShaderSrc = PbrPipelineContract::vertexShaderSource().c_str();
const char* kFragmentShaderSrc = PbrPipelineContract::fragmentShaderSource().c_str();
const char* kFullscreenVertexShader = R"(#version 320 es
precision highp float;
layout(location = 0) in vec2 aPosition;
out vec2 vUv;
void main() {
    vUv = aPosition * 0.5 + 0.5;
    gl_Position = vec4(aPosition, 0.0, 1.0);
}
)";
const char* kDepthFragmentShader = R"(#version 320 es
precision highp float;
void main() {}
)";

GLuint compileGlShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint linkProgram(const char* vertexSource, const char* fragmentSource) {
    GLuint vertex = compileGlShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fragment = compileGlShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vertex || !fragment) return 0;
    GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

GLuint makeSolidTexture(const unsigned char rgba[4]) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return texture;
}

GLuint makeCyberpunkNightCubemap(int size = 32) {
    static const unsigned char faceColors[6][4] = {
        {96, 28, 72, 255},
        {24, 58, 118, 255},
        {10, 14, 38, 255},
        {52, 44, 64, 255},
        {30, 92, 118, 255},
        {118, 36, 82, 255},
    };
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texture);
    std::vector<unsigned char> face(static_cast<size_t>(size * size * 4));
    for (int faceIndex = 0; faceIndex < 6; ++faceIndex) {
        for (size_t pixel = 0; pixel < face.size(); pixel += 4) {
            std::memcpy(face.data() + pixel, faceColors[faceIndex], 4);
        }
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + faceIndex, 0, GL_RGBA8,
                     size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, face.data());
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    return texture;
}

GLuint makeSolidCubemap(const unsigned char rgba[4], int size = 1) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texture);
    std::vector<unsigned char> face(static_cast<size_t>(size * size * 4));
    for (size_t pixel = 0; pixel < face.size(); pixel += 4) {
        std::memcpy(face.data() + pixel, rgba, 4);
    }
    for (int faceIndex = 0; faceIndex < 6; ++faceIndex) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + faceIndex, 0, GL_RGBA8,
                     size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, face.data());
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    return texture;
}

} // namespace

Gles3Renderer::~Gles3Renderer() {
    shutdown();
}

bool Gles3Renderer::initialize() {
    shaderProgram_ = linkProgram(kVertexShaderSrc, kFragmentShaderSrc);
    shadowProgram_ = linkProgram(
        PbrPipelineContract::shadowVertexShaderSource().c_str(), kDepthFragmentShader);
    bloomProgram_ = linkProgram(
        kFullscreenVertexShader, PbrPipelineContract::bloomShaderSource().c_str());
    tonemapProgram_ = linkProgram(
        kFullscreenVertexShader, PbrPipelineContract::tonemapShaderSource().c_str());
    if (!shaderProgram_ || !shadowProgram_ || !bloomProgram_ || !tonemapProgram_) return false;

    uViewProjLoc_  = glGetUniformLocation(shaderProgram_, "uViewProjection");
    uCameraPosLoc_ = glGetUniformLocation(shaderProgram_, "uCameraPosition");
    uTimeLoc_      = -1;
    uModelLoc_ = glGetUniformLocation(shaderProgram_, "uModel");
    uLightViewProjLoc_ = glGetUniformLocation(shaderProgram_, "uLightViewProjection");

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ibo_);
    glGenFramebuffers(1, &fbo_);
    glGenRenderbuffers(1, &depthRbo_);
    glGenFramebuffers(1, &hdrMsaaFbo_);
    glGenFramebuffers(1, &hdrResolveFbo_);
    glGenRenderbuffers(1, &hdrMsaaColorRbo_);
    glGenFramebuffers(1, &shadowFbo_);

    glGenTextures(1, &shadowTexture_);
    glBindTexture(GL_TEXTURE_2D, shadowTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 2048, 2048, 0,
                 GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTexture_, 0);
    const GLenum noColorAttachment = GL_NONE;
    glDrawBuffers(1, &noColorAttachment);

    const unsigned char white[4] = {255, 255, 255, 255};
    const unsigned char normal[4] = {128, 128, 255, 255};
    const unsigned char orm[4] = {255, 148, 38, 255};
    const unsigned char black[4] = {0, 0, 0, 255};
    const unsigned char asphalt[4] = {18, 20, 28, 255};
    const unsigned char gunmetalOrm[4] = {210, 120, 220, 255};
    fallbackBaseColorTexture_ = makeSolidTexture(asphalt);
    fallbackNormalTexture_ = makeSolidTexture(normal);
    fallbackOrmTexture_ = makeSolidTexture(gunmetalOrm);
    fallbackEmissiveTexture_ = makeSolidTexture(black);
    irradianceCubemap_ = makeCyberpunkNightCubemap(32);
    prefilteredCubemap_ = makeCyberpunkNightCubemap(32);
    const unsigned char brdf[4] = {180, 45, 0, 255};
    brdfLutTexture_ = makeSolidTexture(brdf);

    glGenVertexArrays(1, &fullscreenVao_);
    glGenBuffers(1, &fullscreenVbo_);
    const float fullscreenVertices[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    glBindVertexArray(fullscreenVao_);
    glBindBuffer(GL_ARRAY_BUFFER, fullscreenVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(fullscreenVertices), fullscreenVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, nullptr);
    glBindVertexArray(0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void Gles3Renderer::shutdown() {
    glDeleteFramebuffers(2, bloomFbos_);
    glDeleteTextures(2, bloomTextures_);
    if (brdfLutTexture_) glDeleteTextures(1, &brdfLutTexture_);
    if (prefilteredCubemap_) glDeleteTextures(1, &prefilteredCubemap_);
    if (irradianceCubemap_) glDeleteTextures(1, &irradianceCubemap_);
    if (fallbackEmissiveTexture_) glDeleteTextures(1, &fallbackEmissiveTexture_);
    if (fallbackOrmTexture_) glDeleteTextures(1, &fallbackOrmTexture_);
    if (fallbackNormalTexture_) glDeleteTextures(1, &fallbackNormalTexture_);
    if (fallbackBaseColorTexture_) glDeleteTextures(1, &fallbackBaseColorTexture_);
    if (shadowTexture_) glDeleteTextures(1, &shadowTexture_);
    if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
    if (hdrColorTexture_) glDeleteTextures(1, &hdrColorTexture_);
    if (hdrMsaaColorRbo_) glDeleteRenderbuffers(1, &hdrMsaaColorRbo_);
    if (hdrResolveFbo_) glDeleteFramebuffers(1, &hdrResolveFbo_);
    if (hdrMsaaFbo_) glDeleteFramebuffers(1, &hdrMsaaFbo_);
    if (fullscreenVbo_) glDeleteBuffers(1, &fullscreenVbo_);
    if (fullscreenVao_) glDeleteVertexArrays(1, &fullscreenVao_);
    if (depthRbo_) { glDeleteRenderbuffers(1, &depthRbo_); depthRbo_ = 0; }
    if (fbo_)      { glDeleteFramebuffers(1, &fbo_); fbo_ = 0; }
    if (ibo_)      { glDeleteBuffers(1, &ibo_); ibo_ = 0; }
    if (vbo_)      { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_)      { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
    if (tonemapProgram_) glDeleteProgram(tonemapProgram_);
    if (bloomProgram_) glDeleteProgram(bloomProgram_);
    if (shadowProgram_) glDeleteProgram(shadowProgram_);
    if (shaderProgram_) { glDeleteProgram(shaderProgram_); shaderProgram_ = 0; }
}

void Gles3Renderer::ensureEyeTargets(int width, int height) {
    if (targetWidth_ == width && targetHeight_ == height && hdrColorTexture_ != 0) return;
    targetWidth_ = width;
    targetHeight_ = height;
    depthWidth_ = width;
    depthHeight_ = height;

    if (hdrColorTexture_) glDeleteTextures(1, &hdrColorTexture_);
    glGenTextures(1, &hdrColorTexture_);
    glBindTexture(GL_TEXTURE_2D, hdrColorTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindRenderbuffer(GL_RENDERBUFFER, hdrMsaaColorRbo_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA16F, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH24_STENCIL8, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrMsaaFbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, hdrMsaaColorRbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo_);

    glBindFramebuffer(GL_FRAMEBUFFER, hdrResolveFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrColorTexture_, 0);

    glDeleteFramebuffers(2, bloomFbos_);
    glDeleteTextures(2, bloomTextures_);
    glGenFramebuffers(2, bloomFbos_);
    glGenTextures(2, bloomTextures_);
    for (int i = 0; i < 2; ++i) {
        const int divisor = i == 0 ? 4 : 8;
        glBindTexture(GL_TEXTURE_2D, bloomTextures_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F,
                     std::max(1, width / divisor), std::max(1, height / divisor),
                     0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               bloomTextures_[i], 0);
    }
}

void Gles3Renderer::beginEyeFrame(
    int width,
    int height,
    unsigned int colorTextureId,
    const Color4& clearColor
) {
    destinationTexture_ = colorTextureId;
    ensureEyeTargets(width, height);
    if (colorTextureId != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTextureId, 0);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, hdrMsaaFbo_);

    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Gles3Renderer::renderMesh(
    const MeshData& mesh,
    const Mat4& viewProj,
    const Vec3& cameraWorldPos,
    float timeSeconds,
    const Mat4& model
) {
    if (mesh.vertices.empty() || mesh.indices.empty()) return;

    glUseProgram(shaderProgram_);
    glUniformMatrix4fv(uViewProjLoc_, 1, GL_FALSE, viewProj.m);
    glUniform3f(uCameraPosLoc_, cameraWorldPos.x, cameraWorldPos.y, cameraWorldPos.z);
    glUniformMatrix4fv(uModelLoc_, 1, GL_FALSE, model.m);
    glUniformMatrix4fv(uLightViewProjLoc_, 1, GL_FALSE, lightViewProjection_.m);
    Vec3 sunDirection{};
    Vec3 sunRadiance{};
    CyberpunkVisualPreset::neonTwilightSun(sunDirection, sunRadiance);
    glUniform3f(glGetUniformLocation(shaderProgram_, "uSunDirection"),
                sunDirection.x, sunDirection.y, sunDirection.z);
    glUniform3f(glGetUniformLocation(shaderProgram_, "uSunRadiance"),
                sunRadiance.x, sunRadiance.y, sunRadiance.z);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uUseMaterialTextures"), GL_FALSE);
    glUniform1f(glGetUniformLocation(shaderProgram_, "uClearcoat"), 0.22f);
    glUniform1f(glGetUniformLocation(shaderProgram_, "uClearcoatRoughness"), 0.08f);
    glUniform1f(glGetUniformLocation(shaderProgram_, "uContactAo"), 0.92f);
    glUniform1f(glGetUniformLocation(shaderProgram_, "uWetSurface"), 0.06f);

    const GLuint textures2d[] = {
        fallbackBaseColorTexture_,
        fallbackNormalTexture_,
        fallbackOrmTexture_,
        fallbackEmissiveTexture_
    };
    const char* samplerNames[] = {
        "uBaseColorMap", "uNormalMap", "uOrmMap", "uEmissiveMap"
    };
    for (int unit = 0; unit < 4; ++unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, textures2d[unit]);
        glUniform1i(glGetUniformLocation(shaderProgram_, samplerNames[unit]), unit);
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceCubemap_);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uIrradianceMap"), 4);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilteredCubemap_);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uPrefilteredEnvironmentMap"), 5);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, brdfLutTexture_);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uBrdfLut"), 6);
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, shadowTexture_);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uDirectionalShadowMap"), 7);
    (void)timeSeconds;

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(Vertex)),
                 mesh.vertices.data(),
                 GL_STREAM_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(uint32_t)),
                 mesh.indices.data(),
                 GL_STREAM_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, pos)));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, normal)));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, color)));

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, uv)));

    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indices.size()), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Gles3Renderer::endEyeFrame() {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, hdrMsaaFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hdrResolveFbo_);
    glBlitFramebuffer(0, 0, targetWidth_, targetHeight_,
                      0, 0, targetWidth_, targetHeight_,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(bloomProgram_);
    glUniform1i(glGetUniformLocation(bloomProgram_, "uSource"), 0);
    glUniform1f(glGetUniformLocation(bloomProgram_, "uOffset"), 1.0f);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[0]);
    glViewport(0, 0, std::max(1, targetWidth_ / 4), std::max(1, targetHeight_ / 4));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrColorTexture_);
    glUniform2f(glGetUniformLocation(bloomProgram_, "uTexelSize"),
                1.0f / static_cast<float>(targetWidth_),
                1.0f / static_cast<float>(targetHeight_));
    glUniform1i(glGetUniformLocation(bloomProgram_, "uExtract"), GL_TRUE);
    drawFullscreen(bloomProgram_);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[1]);
    glViewport(0, 0, std::max(1, targetWidth_ / 8), std::max(1, targetHeight_ / 8));
    glBindTexture(GL_TEXTURE_2D, bloomTextures_[0]);
    glUniform2f(glGetUniformLocation(bloomProgram_, "uTexelSize"),
                4.0f / static_cast<float>(targetWidth_),
                4.0f / static_cast<float>(targetHeight_));
    glUniform1i(glGetUniformLocation(bloomProgram_, "uExtract"), GL_FALSE);
    drawFullscreen(bloomProgram_);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[0]);
    glViewport(0, 0, std::max(1, targetWidth_ / 4), std::max(1, targetHeight_ / 4));
    glBindTexture(GL_TEXTURE_2D, bloomTextures_[1]);
    glUniform2f(glGetUniformLocation(bloomProgram_, "uTexelSize"),
                8.0f / static_cast<float>(targetWidth_),
                8.0f / static_cast<float>(targetHeight_));
    glUniform1f(glGetUniformLocation(bloomProgram_, "uOffset"), 0.5f);
    drawFullscreen(bloomProgram_);

    if (destinationTexture_ != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    glViewport(0, 0, targetWidth_, targetHeight_);
    glUseProgram(tonemapProgram_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrColorTexture_);
    glUniform1i(glGetUniformLocation(tonemapProgram_, "uHdrScene"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTextures_[0]);
    glUniform1i(glGetUniformLocation(tonemapProgram_, "uBloom"), 1);
    drawFullscreen(tonemapProgram_);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Gles3Renderer::drawFullscreen(unsigned int program) {
    glUseProgram(program);
    glBindVertexArray(fullscreenVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void Gles3Renderer::renderShadowMap(const MeshData& mesh, const Vec3& focusPoint) {
    if (mesh.vertices.empty() || mesh.indices.empty()) return;

    const Vec3 lightPosition = focusPoint + Vec3{22.0f, 38.0f, 24.0f};
    const Vec3 direction = (focusPoint - lightPosition).normalized();
    const float yaw = std::atan2(-direction.x, -direction.z);
    const float pitch = std::asin(std::clamp(direction.y, -1.0f, 1.0f));
    const Mat4 lightView = Mat4::viewFromPose(
        lightPosition, Quat::fromEulerYXZ(yaw, pitch));
    Mat4 projection{};
    projection.m[0] = 2.0f / 70.0f;
    projection.m[5] = 2.0f / 55.0f;
    projection.m[10] = -2.0f / 100.0f;
    projection.m[14] = -1.0f;
    projection.m[15] = 1.0f;
    lightViewProjection_ = projection * lightView;

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, 2048, 2048);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);
    glUseProgram(shadowProgram_);
    glUniformMatrix4fv(glGetUniformLocation(shadowProgram_, "uLightViewProjection"),
                       1, GL_FALSE, lightViewProjection_.m);
    const Mat4 identity = Mat4::identity();
    glUniformMatrix4fv(glGetUniformLocation(shadowProgram_, "uModel"),
                       1, GL_FALSE, identity.m);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(Vertex)),
                 mesh.vertices.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(uint32_t)),
                 mesh.indices.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, pos)));
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indices.size()),
                   GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace misfits
