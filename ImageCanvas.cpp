#include "ImageCanvas.hpp"
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtx/transform.hpp>
#include <QDebug>
#include <QPainter>
#include <QMatrix3x3>
#include <QMouseEvent>
#include <QMessageBox>
#include <QImageReader>
#include "timing.hpp"

static QPoint position(QMouseEvent* event)
{
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    return event->pos();
#else
    return event->position().toPoint();
#endif
}

inline QMatrix3x3 toQMatrix(glm::mat3 const& m) { return QMatrix3x3(&transpose(m)[0][0]); }

constexpr int OPENGL_MAJOR_VERSION=3;
constexpr int OPENGL_MINOR_VERSION=3;
static QSurfaceFormat makeFormat()
{
    QSurfaceFormat format;
    format.setVersion(OPENGL_MAJOR_VERSION,OPENGL_MINOR_VERSION);
    format.setProfile(QSurfaceFormat::CoreProfile);
    return format;
}

ImageCanvas::ImageCanvas(ToolsWidget* tools, QWidget* parent)
    : QOpenGLWidget(parent)
    , tools_(tools)
{
    setFormat(makeFormat());
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    connect(tools_, &ToolsWidget::settingChanged, this, qOverload<>(&QWidget::update));
}

void ImageCanvas::setupBuffers()
{
    if(!vao_)
        glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    if(!vbo_)
        glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLfloat vertices[]=
    {
        -1, -1,
         1, -1,
        -1,  1,
         1,  1,
    };
    glBufferData(GL_ARRAY_BUFFER, sizeof vertices, vertices, GL_STATIC_DRAW);
    constexpr GLuint attribIndex=0;
    constexpr int coordsPerVertex=2;
    glVertexAttribPointer(attribIndex, coordsPerVertex, GL_FLOAT, false, 0, 0);
    glEnableVertexAttribArray(attribIndex);
    glBindVertexArray(0);
}

void ImageCanvas::setupShaders()
{
    {
        const char*const vertSrc = 1+R"(
#version 330
#extension GL_ARB_shading_language_420pack : require
in vec3 vertex;
out vec3 position;
void main()
{
    position=vertex;
    gl_Position=vec4(vertex,1);
}
)";
        if(!displayProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, vertSrc))
           QMessageBox::critical(this, tr("Shader compile failure"),
                                 tr("Failed to compile %1:\n%2").arg("display vertex shader").arg(displayProgram_.log()));
        const char*const fragSrc = 1+R"(
#version 330
#extension GL_ARB_shading_language_420pack : require

uniform float zoomFactor;
uniform mat3 cameraRotation;
uniform float viewportAspectRatio;
uniform vec3 imageCenterDir;
uniform vec3 imageUpDir;
uniform float opacity;
uniform bool showHorizon;
uniform float distortionTerm1;
uniform float distortionTerm2;
uniform float distortionTerm3;
uniform vec2 imageCenterShift;
uniform float distNormalizationCoef;
uniform vec2 normCoordToTexCoordCoefs;
uniform bool markImageAsJustSelected;

uniform sampler2D tex;
uniform float brightness;
in vec3 position;
out vec4 color;

const float PI = 3.1415926535897932;

#define PROJ_EQUIRECTANGULAR 0
#define PROJ_PERSPECTIVE 1
#define PROJ_FISHEYE 2
uniform int projection;

// Define Chebyshoff approximations for sin and cos. We need high-quality values,
// while some GPUs have very broken implementations, e.g. Intel UHD Graphics 620.
float sin(float x)
{
    x = mod(x+PI, 2*PI)-PI;
    return x*(0.999999599920672 + x*x*(-0.166665526354071 + x*x*(0.00833240298869917 + x*x*(-0.0001980863334175 + x*x*(2.69971463693744e-6 - 2.03622449118901e-8*x*x)))));
}
float cos(float x)
{
    x = mod(x+PI, 2*PI)-PI;
    return 0.999999210782322 + x*x*(-0.499994213384716 + x*x*(0.0416597778065509 + x*x*(-0.00138587899196014 + x*x*(0.0000242029413673591 - 2.19729638194131e-7*x*x))));
}

vec3 calcViewDir()
{
    vec2 pos=position.xy/zoomFactor;
    if(projection==PROJ_EQUIRECTANGULAR)
    {
        if(viewportAspectRatio < 2)
            pos.x *= 0.5*viewportAspectRatio;
        if(viewportAspectRatio > 2)
            pos.y /= 0.5*viewportAspectRatio;
        return cameraRotation*vec3(cos(pos.x*PI)*cos(pos.y*(PI/2)),
                                   sin(pos.x*PI)*cos(pos.y*(PI/2)),
                                   sin(pos.y*(PI/2)));
    }
    else if(projection==PROJ_PERSPECTIVE)
    {
        const float horizViewAngle = 120*PI/180;
        const float camDistToScreen = 0.5 * tan(horizViewAngle);
        pos.y /= viewportAspectRatio;
        return cameraRotation * normalize(vec3(-camDistToScreen, pos));
    }
    else if(projection==PROJ_FISHEYE)
    {
        const float thetaMax=PI;
        float r=length(pos.xy);
        float theta=r*thetaMax;
        if(theta > thetaMax)
            return vec3(0);
        float phi = PI - atan(pos.x,pos.y);
        return cameraRotation*vec3(cos(phi)*sin(theta),
                                   sin(phi)*sin(theta),
                                            cos(theta));
    }

    return vec3(0);
}

float srgbToLinear(float srgb)
{
	float s = step(float(0.04045), srgb);
	float d = 1. - s;
	return s * pow((srgb+0.055)/1.055, float(2.4)) +
	       d * srgb/12.92;
}

float linearToSRGB(float lin)
{
	float s = step(float(0.0031308), lin);
	float d = 1. - s;
	return s * (1.055*pow(lin, float(1./2.4))-0.055) +
	       d *  12.92*lin;
}

vec3 srgbToLinear(vec3 srgb)
{
	vec3 s = step(vec3(0.04045), srgb);
	vec3 d = vec3(1) - s;
	return s * pow((srgb+0.055)/1.055, vec3(2.4)) +
	       d * srgb/12.92;
}

vec3 linearToSRGB(vec3 lin)
{
	vec3 s = step(vec3(0.0031308), lin);
	vec3 d = vec3(1) - s;
	return s * (1.055*pow(lin, vec3(1./2.4))-0.055) +
	       d *  12.92*lin;
}

void main()
{
    const vec3 viewDir = calcViewDir();
    const vec3 zenith = vec3(0,0,1);

    const vec3 imageRightDir = normalize(cross(imageCenterDir, imageUpDir));

    float viewImageCenterDot = dot(viewDir, imageCenterDir);
    float viewImageCenterCross = length(cross(viewDir, imageCenterDir));
    float angle = atan(dot(viewDir, imageUpDir), dot(viewDir, imageRightDir));
    // Undistorted distance
    float ru = distNormalizationCoef * tan(atan(viewImageCenterCross,viewImageCenterDot));

    float ru2 = ru*ru;
    float ru3 = ru2*ru;
    float ru4 = ru2*ru2;
    float a = distortionTerm1, b = distortionTerm2, c = distortionTerm3;
    float distortedR = 0.;
    distortedR = ru*(a*ru3+b*ru2+c*ru+1-a-b-c);

    vec2 centeredTexCoord = normCoordToTexCoordCoefs * (distortedR * vec2(cos(angle), sin(angle)) + imageCenterShift);

    const vec4 texColor = texture(tex, 0.5 + 0.5 * centeredTexCoord);
    bool oppositeToImgDir = viewImageCenterDot < 0.;
    bool validTexPoint = !oppositeToImgDir && abs(centeredTexCoord.s) <= 1 && abs(centeredTexCoord.t) <= 1;
    color = validTexPoint ? vec4(texColor.rgb, opacity) : vec4(0);
    color.rgb = linearToSRGB(brightness*srgbToLinear(color.rgb));

    if(markImageAsJustSelected && validTexPoint)
    {
            color *= 1.3;
    }

    if(showHorizon)
    {
        const vec2 viewElevGrad = vec2(dFdx(viewDir.z), dFdy(viewDir.z));
        if(viewDir.z>0 && viewDir.z*viewDir.z < dot(viewElevGrad, viewElevGrad))
            color = vec4(1,0,0,1);
    }
}
)";
        if(!displayProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, fragSrc))
           QMessageBox::critical(this, tr("Error compiling shader"),
                                 tr("Failed to compile %1:\n%2").arg("display fragment shader").arg(displayProgram_.log()));
        if(!displayProgram_.link())
            throw QMessageBox::critical(this, tr("Error linking shader program"),
                                        tr("Failed to link %1:\n%2").arg("display shader program").arg(displayProgram_.log()));

    }
}

void ImageCanvas::initializeGL()
{
    if(!initializeOpenGLFunctions())
    {
        QMessageBox::critical(this, tr("Error initializing OpenGL"), tr("Failed to initialize OpenGL %1.%2 functions")
                                    .arg(OPENGL_MAJOR_VERSION)
                                    .arg(OPENGL_MINOR_VERSION));
        return;
    }

    GLint anisotropy = 0;
    glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &anisotropy);

    setupBuffers();

    const auto files = tools_->filePaths();
    for(int n = 0; n < files.size(); ++n)
    {
        const auto img = QImage(files[n]).mirrored(true, true);
        const auto [it, _] = imageTextures_.emplace(std::make_pair(files[n], new QOpenGLTexture(img)));
        it->second->bind(0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if(anisotropy > 0)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
    }

    setupShaders();
}

ImageCanvas::~ImageCanvas()
{
    makeCurrent();
}

void ImageCanvas::resizeGL([[maybe_unused]] const int w, [[maybe_unused]] const int h)
{
}

void ImageCanvas::wheelEvent(QWheelEvent*const event)
{
    if(event->modifiers() & Qt::ControlModifier)
    {
        const auto stepSize = event->modifiers() & Qt::ShiftModifier ? 0.1 : 0.5;
        const auto increment = stepSize * event->angleDelta().y()/120.;
        tools_->setZoomFactor(tools_->zoomFactor() + increment);
    }
}

void ImageCanvas::mouseMoveEvent(QMouseEvent*const event)
{
    const auto pos = position(event);
    switch(dragMode_)
    {
    case DragMode::Camera:
    {
        const auto oldPitch=tools_->cameraPitch(), oldYaw=tools_->cameraYaw();
        tools_->setCameraPitch(std::clamp(oldPitch - (prevMouseY_-pos.y())*M_PI/height()/tools_->zoomFactor(), -M_PI/2, M_PI/2));
        tools_->setCameraYaw(std::remainder(oldYaw + (prevMouseX_-pos.x())*2*M_PI/width()/tools_->zoomFactor(), 2*M_PI));
        break;
    }
    default:
        break;
    }
    prevMouseX_=pos.x();
    prevMouseY_=pos.y();
    update();
}

void ImageCanvas::mousePressEvent(QMouseEvent*const event)
{
    const auto pos = position(event);
    setDragMode(DragMode::Camera, pos.x(), pos.y());
}

void ImageCanvas::mouseReleaseEvent(QMouseEvent*)
{
    setDragMode(DragMode::None);
}

void ImageCanvas::keyPressEvent(QKeyEvent*const event)
{
    if(event->modifiers() & (Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier))
        return;
    switch(event->key())
    {
    case Qt::Key_Z:
        ;
    }
    update();
}

void ImageCanvas::paintGL()
{
    if(!isVisible()) return;
    glViewport(0, 0, width(), height());
    glBindVertexArray(vao_);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    displayProgram_.bind();
    glActiveTexture(GL_TEXTURE0);
    displayProgram_.setUniformValue("tex", 0);
    displayProgram_.setUniformValue("zoomFactor", tools_->zoomFactor());
    displayProgram_.setUniformValue("viewportAspectRatio", float(width())/height());
    const auto camYaw=glm::rotate(tools_->cameraYaw(), glm::vec3(0,0,1));
    const auto camPitch=glm::rotate(tools_->cameraPitch(), glm::vec3(0,-1,0));
    displayProgram_.setUniformValue("cameraRotation", toQMatrix(camYaw*camPitch));
    displayProgram_.setUniformValue("showHorizon", tools_->horizonLineEnabled());

    // Make sure the selected image is displayed the last
    const auto& selectedPath = tools_->selectedFilePath();
    const auto selectedIt = imageTextures_.find(selectedPath);
    std::vector<decltype(imageTextures_.begin())> iterators;
    for(auto it = imageTextures_.begin(); it != imageTextures_.end(); ++it)
    {
            if(it == selectedIt) continue;
            iterators.push_back(it);
    }
    if(selectedIt != imageTextures_.end())
            iterators.push_back(selectedIt);

    for(const auto& imageTexIt : iterators)
    {
        if(!tools_->fileIsChecked(imageTexIt->first))
            continue;
        imageTexIt->second->bind();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, tools_->textureFilterEnabled() ? GL_LINEAR : GL_NEAREST);
        const float W = imageTexIt->second->width();
        const float H = imageTexIt->second->height();
        const float minSize = std::min(W,H);
        // TODO: get a handle for the image and use it to prevent map search for each uniform
        const float imageSmallerSideFoV = tools_->imageSmallerSideFoV(imageTexIt->first);
        displayProgram_.setUniformValue("distNormalizationCoef",
                                        float(1. / (std::tan(imageSmallerSideFoV / 2.))));
        displayProgram_.setUniformValue("normCoordToTexCoordCoefs", (minSize-1) * QVector2D(1./W,1./H));
        displayProgram_.setUniformValue("imageCenterShift", 2. / (minSize-1) * tools_->imageCenterShift(imageTexIt->first));
        displayProgram_.setUniformValue("distortionTerm1", tools_->distortionA(imageTexIt->first));
        displayProgram_.setUniformValue("distortionTerm2", tools_->distortionB(imageTexIt->first));
        displayProgram_.setUniformValue("distortionTerm3", tools_->distortionC(imageTexIt->first));
        displayProgram_.setUniformValue("markImageAsJustSelected", tools_->fileWasJustSelected() && imageTexIt==selectedIt);

        displayProgram_.setUniformValue("imageCenterDir", tools_->imageCenterDir(imageTexIt->first));
        displayProgram_.setUniformValue("imageUpDir", tools_->imageUpDir(imageTexIt->first));
        displayProgram_.setUniformValue("brightness", tools_->brightness(imageTexIt->first));
        displayProgram_.setUniformValue("opacity", tools_->opacity(imageTexIt->first));
        displayProgram_.setUniformValue("projection", int(tools_->projection()));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    glBindVertexArray(0);
    glDisable(GL_BLEND);
}
