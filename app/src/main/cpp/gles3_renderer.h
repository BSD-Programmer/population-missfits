#pragma once

#include "math3d.h"
#include "character_skin.h"

namespace misfits {

class Gles3Renderer {
public:
    Gles3Renderer() = default;
    ~Gles3Renderer();

    bool initialize();
    void shutdown();

    void beginEyeFrame(
        int width,
        int height,
        unsigned int colorTextureId,
        const Color4& clearColor
    );

    void renderMesh(
        const MeshData& mesh,
        const Mat4& viewProj,
        const Vec3& cameraWorldPos,
        float timeSeconds,
        const Mat4& model = Mat4::identity()
    );

    void endEyeFrame();
    void renderShadowMap(const MeshData& mesh, const Vec3& focusPoint);

private:
    unsigned int shaderProgram_ = 0;
    unsigned int vao_ = 0;
    unsigned int vbo_ = 0;
    unsigned int ibo_ = 0;
    unsigned int fbo_ = 0;
    unsigned int depthRbo_ = 0;
    unsigned int destinationTexture_ = 0;
    unsigned int hdrMsaaFbo_ = 0;
    unsigned int hdrResolveFbo_ = 0;
    unsigned int hdrMsaaColorRbo_ = 0;
    unsigned int hdrColorTexture_ = 0;
    unsigned int shadowFbo_ = 0;
    unsigned int shadowTexture_ = 0;
    unsigned int shadowProgram_ = 0;
    unsigned int bloomProgram_ = 0;
    unsigned int tonemapProgram_ = 0;
    unsigned int fullscreenVao_ = 0;
    unsigned int fullscreenVbo_ = 0;
    unsigned int fallbackBaseColorTexture_ = 0;
    unsigned int fallbackNormalTexture_ = 0;
    unsigned int fallbackOrmTexture_ = 0;
    unsigned int fallbackEmissiveTexture_ = 0;
    unsigned int irradianceCubemap_ = 0;
    unsigned int prefilteredCubemap_ = 0;
    unsigned int brdfLutTexture_ = 0;
    unsigned int bloomTextures_[2] = {0, 0};
    unsigned int bloomFbos_[2] = {0, 0};
    int depthWidth_ = 0;
    int depthHeight_ = 0;
    int targetWidth_ = 0;
    int targetHeight_ = 0;

    int uViewProjLoc_ = -1;
    int uCameraPosLoc_ = -1;
    int uTimeLoc_ = -1;
    int uModelLoc_ = -1;
    int uLightViewProjLoc_ = -1;
    Mat4 lightViewProjection_ = Mat4::identity();

    void ensureEyeTargets(int width, int height);
    void drawFullscreen(unsigned int program);
};

} // namespace misfits
