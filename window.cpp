#include "window.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QFocusEvent>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kNearPlane = 0.1f;
constexpr float kFarPlane = 100.0f;

QPoint mousePoint(const QMouseEvent* event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

QString buttonStyle(const QColor& color)
{
    const QString textColor = color.lightness() > 128 ? "black" : "white";
    return QString("background-color: %1; color: %2;").arg(color.name(), textColor);
}
} // namespace

Window::Window()
{
    setFocusPolicy(Qt::StrongFocus);

    // Add label for FPS
    auto* fpsLabel = new QLabel("FPS: 0", this);
    fpsLabel->setStyleSheet("QLabel { color: white; }");
    fpsLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    fpsLabel->adjustSize();
    fpsLabel->move(0, 0);
    fpsLabel->raise();

    connect(this, &Window::fpsUpdated, [fpsLabel](double fps) {
        fpsLabel->setText(QString("FPS: %1").arg(fps, 0, 'f', 0));
        fpsLabel->adjustSize();
    });

    buildUi();

    frameTimer_.start();
    cameraTimer_.start();
}

Window::~Window()
{
    makeCurrent();
    destroyFramebuffers();
    quadVao_.destroy();
    quadVbo_.destroy();
    gltfmodel_.reset();
    compositeProgram_.reset();
    blurProgram_.reset();
    ssaoProgram_.reset();
    program_.reset();
    doneCurrent();
}

void Window::buildUi()
{
    panel_ = new QWidget(this);
    panel_->setObjectName("controlPanel");
    panel_->setAttribute(Qt::WA_StyledBackground, true);
    panel_->setFixedWidth(340);
    panel_->setStyleSheet("#controlPanel { background-color: rgba(20, 20, 20, 200); border-radius: 8px; }"
                          "QLabel, QCheckBox { color: white; }");

    auto* grid = new QGridLayout(panel_);
    grid->setContentsMargins(10, 10, 10, 10);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);

    int row = 0;

    auto addSection = [&](const QString& title) {
        auto* label = new QLabel(QString("<b>%1</b>").arg(title));
        grid->addWidget(label, row, 0, 1, 3);
        ++row;
    };

    auto addSlider = [&](const QString& label,
                         double minValue,
                         double maxValue,
                         double value,
                         const std::function<void(double)>& onChanged,
                         bool integer = false) {
        auto* name = new QLabel(label);
        auto* slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, 1000);
        slider->setValue(static_cast<int>(std::lround((value - minValue) / (maxValue - minValue) * 1000.0)));

        auto* valueLabel = new QLabel;
        valueLabel->setMinimumWidth(42);
        valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto updateLabel = [valueLabel, minValue, maxValue, integer](int sliderValue) {
            double current = minValue + (maxValue - minValue) * sliderValue / 1000.0;
            if (integer) {
                current = std::round(current);
                valueLabel->setText(QString::number(static_cast<long long>(current)));
            } else {
                valueLabel->setText(QString::number(current, 'f', 2));
            }
        };
        updateLabel(slider->value());

        connect(slider, &QSlider::valueChanged, this, [=](int sliderValue) {
            updateLabel(sliderValue);
            double current = minValue + (maxValue - minValue) * sliderValue / 1000.0;
            if (integer)
                current = std::round(current);
            onChanged(current);
            update();
        });

        grid->addWidget(name, row, 0);
        grid->addWidget(slider, row, 1);
        grid->addWidget(valueLabel, row, 2);
        ++row;
    };

    auto addColorButton = [&](const QString& label, QColor& color) {
        auto* name = new QLabel(label);
        auto* button = new QPushButton(color.name());
        button->setStyleSheet(buttonStyle(color));
        QColor* colorPtr = &color;
        connect(button, &QPushButton::clicked, this, [this, button, colorPtr]() {
            const QColor selected = QColorDialog::getColor(*colorPtr, this, "Choose light color");
            if (selected.isValid()) {
                *colorPtr = selected;
                button->setText(selected.name());
                button->setStyleSheet(buttonStyle(selected));
                update();
            }
        });
        grid->addWidget(name, row, 0);
        grid->addWidget(button, row, 1, 1, 2);
        ++row;
    };

    addSection("Morph");
    addSlider("Sphere morph", 0.0, 1.0, morph_, [this](double value) { morph_ = static_cast<float>(value); });

    addSection("Material");
    addSlider("Ambient", 0.0, 1.0, ambientStrength_, [this](double value) {
        ambientStrength_ = static_cast<float>(value);
    });
    addSlider("Specular", 0.0, 1.0, specularStrength_, [this](double value) {
        specularStrength_ = static_cast<float>(value);
    });
    addSlider("Shininess", 1.0, 128.0, shininess_, [this](double value) {
        shininess_ = static_cast<float>(value);
    });

    addSection("Directional light");
    {
        auto* enabled = new QCheckBox("Enabled");
        enabled->setChecked(dirLightEnabled_);
        connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
            dirLightEnabled_ = checked;
            update();
        });
        grid->addWidget(enabled, row, 0, 1, 3);
        ++row;
    }
    addSlider("Direction X", -1.0, 1.0, dirLightDir_.x(), [this](double value) {
        dirLightDir_.setX(static_cast<float>(value));
    });
    addSlider("Direction Y", -1.0, 1.0, dirLightDir_.y(), [this](double value) {
        dirLightDir_.setY(static_cast<float>(value));
    });
    addSlider("Direction Z", -1.0, 1.0, dirLightDir_.z(), [this](double value) {
        dirLightDir_.setZ(static_cast<float>(value));
    });
    addSlider("Intensity", 0.0, 3.0, dirLightIntensity_, [this](double value) {
        dirLightIntensity_ = static_cast<float>(value);
    });
    addColorButton("Color", dirLightColor_);

    addSection("Spot light");
    {
        auto* enabled = new QCheckBox("Enabled");
        enabled->setChecked(spotLightEnabled_);
        connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
            spotLightEnabled_ = checked;
            update();
        });
        grid->addWidget(enabled, row, 0, 1, 3);
        ++row;
    }
    addSlider("Position X", -5.0, 5.0, spotLightPos_.x(), [this](double value) {
        spotLightPos_.setX(static_cast<float>(value));
    });
    addSlider("Position Y", -5.0, 5.0, spotLightPos_.y(), [this](double value) {
        spotLightPos_.setY(static_cast<float>(value));
    });
    addSlider("Position Z", -5.0, 5.0, spotLightPos_.z(), [this](double value) {
        spotLightPos_.setZ(static_cast<float>(value));
    });
    addSlider("Intensity", 0.0, 3.0, spotLightIntensity_, [this](double value) {
        spotLightIntensity_ = static_cast<float>(value);
    });
    addSlider("Inner angle", 0.0, 60.0, spotInnerAngle_, [this](double value) {
        spotInnerAngle_ = static_cast<float>(value);
    });
    addSlider("Outer angle", 0.0, 90.0, spotOuterAngle_, [this](double value) {
        spotOuterAngle_ = static_cast<float>(value);
    });
    addColorButton("Color", spotLightColor_);

    addSection("SSAO");
    {
        auto* enabled = new QCheckBox("SSAO enabled");
        enabled->setChecked(ssaoEnabled_);
        connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
            ssaoEnabled_ = checked;
            update();
        });
        grid->addWidget(enabled, row, 0, 1, 3);
        ++row;
    }
    {
        auto* show = new QCheckBox("Show SSAO buffer");
        show->setChecked(showSsao_);
        connect(show, &QCheckBox::toggled, this, [this](bool checked) {
            showSsao_ = checked;
            update();
        });
        grid->addWidget(show, row, 0, 1, 3);
        ++row;
    }
    addSlider("Samples", 1.0, 64.0, ssaoSampleCount_, [this](double value) {
        ssaoSampleCount_ = std::clamp(static_cast<int>(std::lround(value)), 1, kMaxSsaoSamples);
    }, true);
    addSlider("Radius", 0.05, 1.5, ssaoRadius_, [this](double value) {
        ssaoRadius_ = static_cast<float>(value);
    });
    addSlider("Bias", 0.0, 0.1, ssaoBias_, [this](double value) {
        ssaoBias_ = static_cast<float>(value);
    });
    addSlider("Strength", 0.0, 1.0, ssaoStrength_, [this](double value) {
        ssaoStrength_ = static_cast<float>(value);
    });
    addSlider("Blur radius", 0.0, 6.0, ssaoBlurRadius_, [this](double value) {
        ssaoBlurRadius_ = std::clamp(static_cast<int>(std::lround(value)), 0, 6);
    }, true);
    addSlider("Depth threshold", 0.0, 0.2, ssaoBlurDepthThreshold_, [this](double value) {
        ssaoBlurDepthThreshold_ = static_cast<float>(value);
    });

    auto* controls = new QLabel("Controls: WASDQE to move, drag mouse to look");
    grid->addWidget(controls, row, 0, 1, 3);
    ++row;

    panel_->adjustSize();
    panel_->raise();
}

void Window::onInit()
{
    // Configure shaders
    program_ = std::make_unique<QOpenGLShaderProgram>(this);
    program_->addShaderFromSourceFile(QOpenGLShader::Vertex, ":/shaders/template.vs");
    program_->addShaderFromSourceFile(QOpenGLShader::Fragment, ":/shaders/template.fs");
    if (!program_->link()) {
        qDebug() << "Ошибка линковки:" << program_->log();
    }
    program_->bind();

    // Load model
    gltfmodel_ = std::make_unique<GltfModel>();
    GltfLoader loader = GltfLoader();
    if (loader.loadModel(*gltfmodel_, ":/models/coliseum.glb") != 0) {
        qDebug() << "Ошибка загрузки модели";
    }

    gltfmodel_->translateToCoordinates(0.0, 0.0, 0.0);
    gltfmodel_->fitToBoundingBox(1.0, 1.0, 1.0);
    gltfmodel_->onInit(*program_);

    // Configure uniforms
    modelUniform_ = program_->uniformLocation("model");
    viewUniform_ = program_->uniformLocation("view");
    projectionUniform_ = program_->uniformLocation("projection");

    viewPosUniform_ = program_->uniformLocation("view_pos");
    morphUniform_ = program_->uniformLocation("morph");
    baseColorUniform_ = program_->uniformLocation("base_color");
    ambientUniform_ = program_->uniformLocation("ambient_strength");
    specularUniform_ = program_->uniformLocation("specular_strength");
    shininessUniform_ = program_->uniformLocation("shininess");
    dirEnabledUniform_ = program_->uniformLocation("dir_light_enabled");
    dirDirectionUniform_ = program_->uniformLocation("dir_light_dir");
    dirColorUniform_ = program_->uniformLocation("dir_light_color");
    spotEnabledUniform_ = program_->uniformLocation("spot_light_enabled");
    spotPosUniform_ = program_->uniformLocation("spot_light_pos");
    spotDirectionUniform_ = program_->uniformLocation("spot_light_dir");
    spotColorUniform_ = program_->uniformLocation("spot_light_color");
    spotInnerUniform_ = program_->uniformLocation("spot_inner_cos");
    spotOuterUniform_ = program_->uniformLocation("spot_outer_cos");
    program_->release();

    auto createPostProgram = [this](const QString& fragmentPath) {
        auto program = std::make_unique<QOpenGLShaderProgram>(this);
        program->addShaderFromSourceFile(QOpenGLShader::Vertex, ":/shaders/post.vs");
        program->addShaderFromSourceFile(QOpenGLShader::Fragment, fragmentPath);
        if (!program->link())
            qDebug() << "Post shader link error" << fragmentPath << program->log();
        return program;
    };
    ssaoProgram_ = createPostProgram(":/shaders/ssao.fs");
    blurProgram_ = createPostProgram(":/shaders/blur.fs");
    compositeProgram_ = createPostProgram(":/shaders/composite.fs");

    // Fullscreen quad for post-processing passes
    constexpr std::array<GLfloat, 12> quadVertices = {
        -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f,
        -1.0f, 1.0f,  1.0f, -1.0f, 1.0f, 1.0f,
    };
    quadVao_.create();
    quadVao_.bind();
    quadVbo_.create();
    quadVbo_.bind();
    quadVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
    quadVbo_.allocate(quadVertices.data(), static_cast<int>(quadVertices.size() * sizeof(GLfloat)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat), nullptr);
    quadVao_.release();
    quadVbo_.release();

    generateSsaoKernel();

    model_.setToIdentity();
    view_.setToIdentity();

    initialized_ = true;
    if (viewWidth_ == 0 || viewHeight_ == 0) {
        viewWidth_ = static_cast<size_t>(std::max(1, this->width()));
        viewHeight_ = static_cast<size_t>(std::max(1, this->height()));
    }
    recreateFramebuffers();

    // Enable depth test and face culling
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    cameraTimer_.restart();
}

void Window::generateSsaoKernel()
{
    std::uniform_real_distribution<float> randomFloats(0.0f, 1.0f);
    std::default_random_engine generator;
    for (int i = 0; i < kMaxSsaoSamples; ++i) {
        QVector3D sample(randomFloats(generator) * 2.0f - 1.0f,
                         randomFloats(generator) * 2.0f - 1.0f,
                         randomFloats(generator));
        sample.normalize();
        sample *= randomFloats(generator);

        float scale = static_cast<float>(i) / static_cast<float>(kMaxSsaoSamples);
        scale = 0.1f + scale * scale * (1.0f - 0.1f);
        ssaoSamples_[i] = sample * scale;
    }
}

void Window::destroyFramebuffers()
{
    auto deleteFramebuffer = [this](GLuint& fbo) {
        if (fbo != 0) {
            glDeleteFramebuffers(1, &fbo);
            fbo = 0;
        }
    };
    auto deleteTexture = [this](GLuint& texture) {
        if (texture != 0) {
            glDeleteTextures(1, &texture);
            texture = 0;
        }
    };

    deleteFramebuffer(sceneFbo_);
    deleteFramebuffer(ssaoFbo_);
    deleteFramebuffer(ssaoBlurFbo_);
    deleteTexture(sceneColorTex_);
    deleteTexture(sceneNormalTex_);
    deleteTexture(sceneDepthTex_);
    deleteTexture(ssaoTex_);
    deleteTexture(ssaoBlurTex_);
}

void Window::recreateFramebuffers()
{
    if (!initialized_ || viewWidth_ == 0 || viewHeight_ == 0)
        return;

    destroyFramebuffers();

    const int width = static_cast<int>(viewWidth_);
    const int height = static_cast<int>(viewHeight_);

    auto createTexture = [this, width, height](GLuint& texture,
                                               GLint internalFormat,
                                               GLenum format,
                                               GLenum type,
                                               GLenum filter) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    createTexture(sceneColorTex_, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_LINEAR);
    createTexture(sceneNormalTex_, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_LINEAR);
    createTexture(sceneDepthTex_, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_NEAREST);
    createTexture(ssaoTex_, GL_R16F, GL_RED, GL_FLOAT, GL_LINEAR);
    createTexture(ssaoBlurTex_, GL_R16F, GL_RED, GL_FLOAT, GL_LINEAR);

    // Scene FBO: lit color, view-space normals and depth
    glGenFramebuffers(1, &sceneFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColorTex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, sceneNormalTex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sceneDepthTex_, 0);
    const GLenum sceneBuffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, sceneBuffers);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        qDebug() << "Scene framebuffer is incomplete";

    // Raw SSAO buffer FBO
    glGenFramebuffers(1, &ssaoFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ssaoFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ssaoTex_, 0);
    const GLenum singleBuffer[1] = {GL_COLOR_ATTACHMENT0};
    glDrawBuffers(1, singleBuffer);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        qDebug() << "SSAO framebuffer is incomplete";

    // Filtered SSAO buffer FBO
    glGenFramebuffers(1, &ssaoBlurFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ssaoBlurFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ssaoBlurTex_, 0);
    glDrawBuffers(1, singleBuffer);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        qDebug() << "SSAO blur framebuffer is incomplete";

    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
}

void Window::onRender()
{
    const float dt = std::min(cameraTimer_.restart() / 1000.0f, 0.1f);
    updateCamera(dt);

    if (!initialized_ || sceneFbo_ == 0 || viewWidth_ == 0 || viewHeight_ == 0) {
        update();
        return;
    }

    const QVector3D forward = forwardDirection();
    const QVector3D right = QVector3D::crossProduct(forward, QVector3D(0.0f, 1.0f, 0.0f)).normalized();
    const QVector3D up = QVector3D::crossProduct(right, forward).normalized();
    view_.setToIdentity();
    view_.lookAt(cameraPos_, cameraPos_ + forward, up);

    // Geometry/lighting pass into the scene framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glViewport(0, 0, static_cast<GLint>(viewWidth_), static_cast<GLint>(viewHeight_));
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    program_->bind();

    program_->setUniformValue(modelUniform_, model_);
    program_->setUniformValue(viewUniform_, view_);
    program_->setUniformValue(projectionUniform_, projection_);
    program_->setUniformValue(viewPosUniform_, cameraPos_);
    program_->setUniformValue(morphUniform_, morph_);
    program_->setUniformValue(baseColorUniform_, baseColor_);
    program_->setUniformValue(ambientUniform_, ambientStrength_);
    program_->setUniformValue(specularUniform_, specularStrength_);
    program_->setUniformValue(shininessUniform_, shininess_);

    const QVector3D dirColor = QVector3D(dirLightColor_.redF(), dirLightColor_.greenF(), dirLightColor_.blueF())
                               * dirLightIntensity_;
    const QVector3D dirDirection = dirLightDir_.lengthSquared() > 1e-6f
                                       ? dirLightDir_.normalized()
                                       : QVector3D(0.0f, 1.0f, 0.0f);
    program_->setUniformValue(dirEnabledUniform_, dirLightEnabled_ ? 1.0f : 0.0f);
    program_->setUniformValue(dirDirectionUniform_, dirDirection);
    program_->setUniformValue(dirColorUniform_, dirColor);

    const QVector3D spotColor = QVector3D(spotLightColor_.redF(), spotLightColor_.greenF(), spotLightColor_.blueF())
                                * spotLightIntensity_;
    const QVector3D spotDirection = spotLightPos_.lengthSquared() > 1e-6f
                                        ? -spotLightPos_.normalized()
                                        : QVector3D(0.0f, -1.0f, 0.0f);
    const float innerAngle = std::min(spotInnerAngle_, spotOuterAngle_);
    const float outerAngle = std::max(spotInnerAngle_, spotOuterAngle_);
    const float innerCos = std::cos(innerAngle * kPi / 180.0f);
    const float outerCos = std::cos(outerAngle * kPi / 180.0f);
    program_->setUniformValue(spotEnabledUniform_, spotLightEnabled_ ? 1.0f : 0.0f);
    program_->setUniformValue(spotPosUniform_, spotLightPos_);
    program_->setUniformValue(spotDirectionUniform_, spotDirection);
    program_->setUniformValue(spotColorUniform_, spotColor);
    program_->setUniformValue(spotInnerUniform_, innerCos);
    program_->setUniformValue(spotOuterUniform_, outerCos);

    program_->release();

    gltfmodel_->onRender(*program_);

    const bool runSsao = ssaoEnabled_ || showSsao_;
    if (runSsao) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);

        // SSAO pass: reconstruct view-space positions from the depth texture
        glBindFramebuffer(GL_FRAMEBUFFER, ssaoFbo_);
        glViewport(0, 0, static_cast<GLint>(viewWidth_), static_cast<GLint>(viewHeight_));
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ssaoProgram_->bind();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneDepthTex_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, sceneNormalTex_);
        ssaoProgram_->setUniformValue("depth_tex", 0);
        ssaoProgram_->setUniformValue("normal_tex", 1);
        ssaoProgram_->setUniformValue("projection", projection_);
        ssaoProgram_->setUniformValue("inv_projection", projection_.inverted());
        ssaoProgram_->setUniformValueArray("samples", ssaoSamples_.data(), kMaxSsaoSamples);
        ssaoProgram_->setUniformValue("sample_count", ssaoSampleCount_);
        ssaoProgram_->setUniformValue("radius", ssaoRadius_);
        ssaoProgram_->setUniformValue("bias", ssaoBias_);

        quadVao_.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);
        quadVao_.release();
        ssaoProgram_->release();

        // Depth-aware bilateral blur pass to remove the SSAO noise
        glBindFramebuffer(GL_FRAMEBUFFER, ssaoBlurFbo_);
        glViewport(0, 0, static_cast<GLint>(viewWidth_), static_cast<GLint>(viewHeight_));
        glClear(GL_COLOR_BUFFER_BIT);

        blurProgram_->bind();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ssaoTex_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, sceneDepthTex_);
        blurProgram_->setUniformValue("ssao_tex", 0);
        blurProgram_->setUniformValue("depth_tex", 1);
        blurProgram_->setUniformValue("texel_size",
                                      QVector2D(1.0f / static_cast<float>(viewWidth_),
                                                1.0f / static_cast<float>(viewHeight_)));
        blurProgram_->setUniformValue("blur_radius", ssaoBlurRadius_);
        blurProgram_->setUniformValue("depth_threshold", ssaoBlurDepthThreshold_);
        blurProgram_->setUniformValue("near_plane", kNearPlane);
        blurProgram_->setUniformValue("far_plane", kFarPlane);

        quadVao_.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);
        quadVao_.release();
        blurProgram_->release();
    }

    // Composite pass to the widget's default framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    glViewport(0, 0, static_cast<GLint>(viewWidth_), static_cast<GLint>(viewHeight_));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    compositeProgram_->bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneColorTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, runSsao ? ssaoBlurTex_ : sceneColorTex_);
    compositeProgram_->setUniformValue("scene_tex", 0);
    compositeProgram_->setUniformValue("ssao_tex", 1);
    compositeProgram_->setUniformValue("ssao_enabled", ssaoEnabled_ ? 1.0f : 0.0f);
    compositeProgram_->setUniformValue("show_ssao", showSsao_ ? 1.0f : 0.0f);
    compositeProgram_->setUniformValue("ssao_strength", ssaoStrength_);

    quadVao_.bind();
    glDrawArrays(GL_TRIANGLES, 0, 6);
    quadVao_.release();
    compositeProgram_->release();

    update();
}

void Window::onResize(const size_t width, const size_t height)
{
    viewWidth_ = width;
    viewHeight_ = height;
    glViewport(0, 0, static_cast<GLint>(width), static_cast<GLint>(height));

    const auto aspect = static_cast<float>(width) / static_cast<float>(height ? height : 1);
    projection_.setToIdentity();
    projection_.perspective(60.0f, aspect, kNearPlane, kFarPlane);

    if (initialized_)
        recreateFramebuffers();

    if (panel_) {
        panel_->adjustSize();
        panel_->move(this->width() - panel_->width() - 10, 10);
        panel_->raise();
    }
}

QVector3D Window::forwardDirection() const
{
    const float yawRad = yaw_ * kPi / 180.0f;
    const float pitchRad = pitch_ * kPi / 180.0f;
    return QVector3D(std::cos(pitchRad) * std::cos(yawRad),
                     std::sin(pitchRad),
                     std::cos(pitchRad) * std::sin(yawRad))
        .normalized();
}

void Window::updateCamera(float dt)
{
    const QVector3D forward = forwardDirection();
    const QVector3D right = QVector3D::crossProduct(forward, QVector3D(0.0f, 1.0f, 0.0f)).normalized();
    const QVector3D up(0.0f, 1.0f, 0.0f);

    QVector3D velocity;
    if (keys_.contains(Qt::Key_W))
        velocity += forward;
    if (keys_.contains(Qt::Key_S))
        velocity -= forward;
    if (keys_.contains(Qt::Key_D))
        velocity += right;
    if (keys_.contains(Qt::Key_A))
        velocity -= right;
    if (keys_.contains(Qt::Key_E))
        velocity += up;
    if (keys_.contains(Qt::Key_Q))
        velocity -= up;

    if (!velocity.isNull())
        cameraPos_ += velocity.normalized() * cameraSpeed_ * dt;
}

void Window::keyPressEvent(QKeyEvent* event)
{
    keys_.insert(event->key());
    event->accept();
}

void Window::keyReleaseEvent(QKeyEvent* event)
{
    keys_.remove(event->key());
    event->accept();
}

void Window::mousePressEvent(QMouseEvent* event)
{
    setFocus();
    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) {
        looking_ = true;
        lastMousePos_ = mousePoint(event);
        event->accept();
        return;
    }
    OpenGLWidget::mousePressEvent(event);
}

void Window::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) {
        looking_ = false;
        event->accept();
        return;
    }
    OpenGLWidget::mouseReleaseEvent(event);
}

void Window::mouseMoveEvent(QMouseEvent* event)
{
    if (looking_) {
        const QPoint current = mousePoint(event);
        const QPoint delta = current - lastMousePos_;
        lastMousePos_ = current;
        yaw_ += delta.x() * mouseSensitivity_;
        pitch_ -= delta.y() * mouseSensitivity_;
        pitch_ = std::clamp(pitch_, -89.0f, 89.0f);
        event->accept();
        return;
    }
    OpenGLWidget::mouseMoveEvent(event);
}

void Window::focusOutEvent(QFocusEvent* event)
{
    keys_.clear();
    looking_ = false;
    OpenGLWidget::focusOutEvent(event);
}
