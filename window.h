#pragma once

#include "gltfloader/gltfloader.h"
#include "openglwidget.h"

#include <QColor>
#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QPoint>
#include <QSet>
#include <QVector3D>
#include <QWidget>

#include <array>
#include <memory>

class QKeyEvent;
class QMouseEvent;
class QFocusEvent;

class Window : public OpenGLWidget
{
    Q_OBJECT

public:
    Window();
    ~Window();

    void onInit() override;
    void onRender() override;
    void onResize(size_t width, size_t height) override;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    static constexpr int kMaxSsaoSamples = 64;

    void buildUi();
    void updateCamera(float dt);
    QVector3D forwardDirection() const;
    void generateSsaoKernel();
    void recreateFramebuffers();
    void destroyFramebuffers();

    QElapsedTimer frameTimer_;
    QElapsedTimer cameraTimer_;

    GLint modelUniform_ = -1;
    GLint viewUniform_ = -1;
    GLint projectionUniform_ = -1;

    GLint viewPosUniform_ = -1;
    GLint morphUniform_ = -1;
    GLint baseColorUniform_ = -1;
    GLint ambientUniform_ = -1;
    GLint specularUniform_ = -1;
    GLint shininessUniform_ = -1;

    GLint dirEnabledUniform_ = -1;
    GLint dirDirectionUniform_ = -1;
    GLint dirColorUniform_ = -1;

    GLint spotEnabledUniform_ = -1;
    GLint spotPosUniform_ = -1;
    GLint spotDirectionUniform_ = -1;
    GLint spotColorUniform_ = -1;
    GLint spotInnerUniform_ = -1;
    GLint spotOuterUniform_ = -1;

    QMatrix4x4 model_;
    QMatrix4x4 view_;
    QMatrix4x4 projection_;

    std::unique_ptr<GltfModel> gltfmodel_;
    std::unique_ptr<QOpenGLShaderProgram> program_;
    std::unique_ptr<QOpenGLShaderProgram> ssaoProgram_;
    std::unique_ptr<QOpenGLShaderProgram> blurProgram_;
    std::unique_ptr<QOpenGLShaderProgram> compositeProgram_;

    QOpenGLBuffer quadVbo_{QOpenGLBuffer::Type::VertexBuffer};
    QOpenGLVertexArrayObject quadVao_;

    QWidget* panel_ = nullptr;

    // Framebuffers and textures for the SSAO pipeline
    GLuint sceneFbo_ = 0;
    GLuint sceneColorTex_ = 0;
    GLuint sceneNormalTex_ = 0;
    GLuint sceneDepthTex_ = 0;

    GLuint ssaoFbo_ = 0;
    GLuint ssaoTex_ = 0;

    GLuint ssaoBlurFbo_ = 0;
    GLuint ssaoBlurTex_ = 0;

    size_t viewWidth_ = 0;
    size_t viewHeight_ = 0;
    bool initialized_ = false;

    std::array<QVector3D, kMaxSsaoSamples> ssaoSamples_{};

    // Free camera
    QVector3D cameraPos_{0.0f, 0.0f, 2.2f};
    float yaw_ = -90.0f;
    float pitch_ = 0.0f;
    float cameraSpeed_ = 1.5f;
    float mouseSensitivity_ = 0.15f;
    bool looking_ = false;
    QPoint lastMousePos_;
    QSet<int> keys_;

    // Morph and lighting parameters
    float morph_ = 0.0f;
    QVector3D baseColor_{0.75f, 0.75f, 0.75f};
    float ambientStrength_ = 0.15f;
    float specularStrength_ = 0.5f;
    float shininess_ = 32.0f;

    bool dirLightEnabled_ = true;
    QVector3D dirLightDir_{1.0f, 1.0f, 1.0f};
    QColor dirLightColor_{255, 0, 0};
    float dirLightIntensity_ = 1.0f;

    bool spotLightEnabled_ = true;
    QVector3D spotLightPos_{-3.0f, 3.0f, 3.0f};
    QColor spotLightColor_{0, 0, 255};
    float spotLightIntensity_ = 3.0f;
    float spotInnerAngle_ = 1.0f;
    float spotOuterAngle_ = 4.0f;

    // SSAO parameters
    bool ssaoEnabled_ = true;
    bool showSsao_ = false;
    int ssaoSampleCount_ = 32;
    float ssaoRadius_ = 0.35f;
    float ssaoBias_ = 0.02f;
    float ssaoStrength_ = 1.0f;
    int ssaoBlurRadius_ = 2;
    float ssaoBlurDepthThreshold_ = 0.02f;
};
