#include "ImageCanvas.hpp"
#include <cmath>
#include <cstring>
#include <glm/gtx/transform.hpp>
#include <QDebug>
#include <QPainter>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QMessageBox>
#include <QImageReader>
#include "timing.hpp"
#include "Utils.hpp"

namespace
{

inline double texCoordToUnitRange(const double texCoord, const double texSize)
{
    return (texSize*texCoord-0.5)/(texSize-1);
}

QPoint position(QMouseEvent* event)
{
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    return event->pos();
#else
    return event->position().toPoint();
#endif
}

constexpr int OPENGL_MAJOR_VERSION=3;
constexpr int OPENGL_MINOR_VERSION=3;
QSurfaceFormat makeFormat()
{
    QSurfaceFormat format;
    format.setVersion(OPENGL_MAJOR_VERSION,OPENGL_MINOR_VERSION);
    format.setProfile(QSurfaceFormat::CoreProfile);
    return format;
}

double invertDistortion(const double distortedR, double ruMax,
                        const double a, const double b, const double c)
{
    double ruMin = 0;
    for(int n = 0; n < 24 && ruMin != ruMax; ++n)
    {
        const double ru = (ruMin + ruMax) / 2;
        const double ru2 = ru*ru;
        const double ru3 = ru2*ru;
        const auto rdCurr = ru*(a*ru3+b*ru2+c*ru+1-a-b-c);
        if(rdCurr < distortedR)
            ruMin = ru;
        else
            ruMax = ru;
    }
    return (ruMin + ruMax) / 2;
}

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
    {
        const char*const vertSrc = 1+R"(
#version 330
in vec4 vertex;
out vec2 texCoord;
uniform mat4 mvp;
void main()
{
    texCoord=vertex.xy*0.5+0.5;
    gl_Position=(mvp*vertex);
}
)";
        if(!controlPointMarkerProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, vertSrc))
           QMessageBox::critical(this, tr("Shader compile failure"),
                                 tr("Failed to compile %1:\n%2").arg("control point marker vertex shader").arg(controlPointMarkerProgram_.log()));
        const char*const fragSrc = 1+R"(
#version 330

uniform sampler2D tex;
in vec2 texCoord;
out vec4 result;
uniform vec4 color;

void main()
{
    result = texture(tex, texCoord) * color;
}
)";
        if(!controlPointMarkerProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, fragSrc))
           QMessageBox::critical(this, tr("Error compiling shader"),
                                 tr("Failed to compile %1:\n%2").arg("control point marker fragment shader").arg(controlPointMarkerProgram_.log()));
        if(!controlPointMarkerProgram_.link())
            throw QMessageBox::critical(this, tr("Error linking shader program"),
                                        tr("Failed to link %1:\n%2").arg("control point marker shader program").arg(controlPointMarkerProgram_.log()));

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

    const QImage markerImg("marker.png");
    controlPointMarkerTexture_.reset(new QOpenGLTexture(markerImg));
    controlPointMarkerTexture_->bind(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    controlPointMarkerTexture_->release();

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
    switch(event->button())
    {
    case Qt::LeftButton:
        setDragMode(DragMode::Camera, pos.x(), pos.y());
        break;
    case Qt::RightButton:
    {
        emit pointMarked(screenPosToCurrentImagePos(pos));
        break;
    }
    default:
        break;
    }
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
    displayProgram_.setUniformValue("zoomFactor", float(tools_->zoomFactor()));
    displayProgram_.setUniformValue("viewportAspectRatio", float(width())/height());
    const auto camYaw=glm::rotate(tools_->cameraYaw(), glm::dvec3(0,0,1));
    const auto camPitch=glm::rotate(tools_->cameraPitch(), glm::dvec3(0,-1,0));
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
        const double W = imageTexIt->second->width();
        const double H = imageTexIt->second->height();
        const double minSize = std::min(W,H);
        // TODO: get a handle for the image and use it to prevent map search for each uniform
        const double imageSmallerSideFoV = tools_->imageSmallerSideFoV(imageTexIt->first);
        displayProgram_.setUniformValue("distNormalizationCoef",
                                        float(1. / (std::tan(imageSmallerSideFoV / 2.))));
        displayProgram_.setUniformValue("normCoordToTexCoordCoefs", (minSize-1) * QVector2D(1./W,1./H));
        displayProgram_.setUniformValue("imageCenterShift", toQVec(2. / (minSize-1) * tools_->imageCenterShift(imageTexIt->first)));
        displayProgram_.setUniformValue("distortionTerm1", float(tools_->distortionA(imageTexIt->first)));
        displayProgram_.setUniformValue("distortionTerm2", float(tools_->distortionB(imageTexIt->first)));
        displayProgram_.setUniformValue("distortionTerm3", float(tools_->distortionC(imageTexIt->first)));
        displayProgram_.setUniformValue("markImageAsJustSelected", tools_->fileWasJustSelected() && imageTexIt==selectedIt);

        displayProgram_.setUniformValue("imageCenterDir", toQVec(tools_->imageCenterDir(imageTexIt->first)));
        displayProgram_.setUniformValue("imageUpDir", toQVec(tools_->imageUpDir(imageTexIt->first)));
        displayProgram_.setUniformValue("brightness", float(tools_->brightness(imageTexIt->first)));
        displayProgram_.setUniformValue("opacity", float(tools_->opacity(imageTexIt->first)));
        displayProgram_.setUniformValue("projection", int(tools_->projection()));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    static const QVector4D controlPointColors[] = {
        {1,1,1,1}, // white
        {1,0,0,1}, // red
        {0,1,0,1}, // green
        {0,0,1,1}, // blue
        {0,1,1,1}, // cyan
        {1,0,1,1}, // magenta
        {1,1,0,1}, // yellow
    };
    if(selectedIt != imageTextures_.end() && tools_->fileIsChecked(selectedIt->first))
    {
        const auto& controlPoints = tools_->controlPoints(selectedIt->first);
        const int selectedCP = tools_->currentControlPoint();
        int cpN = 0;
        for(const auto& imagePos : controlPoints)
        {
            const int currCPN = cpN;
            ++cpN;
            if(std::isnan(imagePos.x()) || std::isnan(imagePos.y()))
                continue;
            controlPointMarkerProgram_.bind();
            glActiveTexture(GL_TEXTURE1);
            controlPointMarkerTexture_->bind();
            controlPointMarkerProgram_.setUniformValue("tex", 1);
            const auto ndcPos = imagePosToScreenNDCPos(selectedIt->first, imagePos);
            QMatrix4x4 mvp;
            mvp.translate(ndcPos.x(), ndcPos.y());
            mvp.scale(double(controlPointMarkerTexture_->width()) / width(),
                      double(controlPointMarkerTexture_->height()) / height());
            if(currCPN == selectedCP)
                mvp.scale(2,2);
            controlPointMarkerProgram_.setUniformValue("mvp", mvp);
            controlPointMarkerProgram_.setUniformValue("color", controlPointColors[currCPN % std::size(controlPointColors)]);
            glActiveTexture(GL_TEXTURE0);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    }

    glBindVertexArray(0);
    glDisable(GL_BLEND);
}

glm::dvec3 ImageCanvas::calcViewDir(QPointF const& screenPosition) const
{
    constexpr double PI = M_PI;
    using namespace glm;
    using namespace std;

    const auto position = dvec2(2,-2) * (dvec2(screenPosition.x() + 0.5, screenPosition.y() + 0.5) / dvec2(width() - 1, height() - 1) - 0.5);
    const auto camYaw=rotate(tools_->cameraYaw(), dvec3(0,0,1));
    const auto camPitch=rotate(tools_->cameraPitch(), dvec3(0,-1,0));
    const auto cameraRotation = mat3(camYaw*camPitch);
    const auto zoomFactor = tools_->zoomFactor();
    const auto viewportAspectRatio = double(width())/height();

    auto pos = position / zoomFactor;
    switch(tools_->projection())
    {
    case ToolsWidget::Projection::Equirectangular:
        if(viewportAspectRatio < 2)
            pos.x *= 0.5*viewportAspectRatio;
        if(viewportAspectRatio > 2)
            pos.y /= 0.5*viewportAspectRatio;
        return cameraRotation*dvec3(cos(pos.x*PI)*cos(pos.y*(PI/2)),
                                    sin(pos.x*PI)*cos(pos.y*(PI/2)),
                                    sin(pos.y*(PI/2)));
    case ToolsWidget::Projection::Perspective:
    {
        const double horizViewAngle = 120*PI/180;
        const double camDistToScreen = 0.5 * tan(horizViewAngle);
        pos.y /= viewportAspectRatio;
        return cameraRotation * normalize(dvec3(-camDistToScreen, pos));
    }
    case ToolsWidget::Projection::Fisheye:
    {
        const double thetaMax=PI;
        const double r=length(dvec2(pos));
        const double theta=r*thetaMax;
        if(theta > thetaMax)
            return dvec3(0);
        const double phi = PI - atan(pos.x,pos.y);
        return cameraRotation*dvec3(cos(phi)*sin(theta),
                                    sin(phi)*sin(theta),
                                             cos(theta));
    }
    }

    return dvec3(0);
}

glm::dvec2 ImageCanvas::viewDirToScreenNDC(glm::dvec3 const& viewDir) const
{
    constexpr double PI = M_PI;
    using namespace glm;
    using namespace std;

    const auto camYaw=glm::rotate(tools_->cameraYaw(), glm::dvec3(0,0,1));
    const auto camPitch=glm::rotate(tools_->cameraPitch(), glm::dvec3(0,-1,0));
    const auto cameraRotation = glm::mat3(camYaw*camPitch);
    const auto zoomFactor = tools_->zoomFactor();
    const auto viewportAspectRatio = double(width())/height();

    dvec2 pos = dvec2(0);
    switch(tools_->projection())
    {
    case ToolsWidget::Projection::Equirectangular:
    {
        const dvec3 unrotated = transpose(cameraRotation) * viewDir;
        double posY = asin(unrotated.z)*(2/PI);
        double posX = atan(unrotated.y, unrotated.x)/PI;
        if(viewportAspectRatio < 2)
            posX /= 0.5*viewportAspectRatio;
        if(viewportAspectRatio > 2)
            posY *= 0.5*viewportAspectRatio;
        pos = dvec2(posX,posY);
        break;
    }
    case ToolsWidget::Projection::Perspective:
    {
        const double horizViewAngle = 120*PI/180;
        const double camDistToScreen = 0.5 * tan(horizViewAngle);
        const dvec3 unrotated = transpose(cameraRotation) * viewDir;
        const dvec3 pos3d = unrotated / unrotated.x * -camDistToScreen;
        const double posX = pos3d.y;
        const double posY = pos3d.z * viewportAspectRatio;
        pos = dvec2(posX,posY);
        break;
    }
    case ToolsWidget::Projection::Fisheye:
    {
        const dvec3 unrotated = transpose(cameraRotation) * viewDir;
        const double thetaMax=PI;
        const double r = acos(unrotated.z) / thetaMax;
        if(r>1) return dvec3(0);
        const double phi = atan(unrotated.y, unrotated.x);
        const double posX = sin(PI - phi);
        const double posY = cos(PI - phi);
        pos = r * dvec2(posX, posY);
        break;
    }
    }

    pos *= zoomFactor;

    return pos;
}

QPointF ImageCanvas::screenPosToCurrentImagePos(QPointF const& pos) const
{
    using namespace glm;

    const auto& selectedPath = tools_->selectedFilePath();
    const auto imageTexIt = imageTextures_.find(selectedPath);
    if(imageTexIt == imageTextures_.end())
        return QPointF(0,0);

    const double W = imageTexIt->second->width();
    const double H = imageTexIt->second->height();
    const dvec3 imageCenterDir = tools_->imageCenterDir(imageTexIt->first);
    const dvec3 imageUpDir = tools_->imageUpDir(imageTexIt->first);
    const double imageSmallerSideFoV = tools_->imageSmallerSideFoV(imageTexIt->first);
    const double distNormalizationCoef = 1. / (std::tan(imageSmallerSideFoV / 2.));
    const double distortionTerm1 = tools_->distortionA(imageTexIt->first);
    const double distortionTerm2 = tools_->distortionB(imageTexIt->first);
    const double distortionTerm3 = tools_->distortionC(imageTexIt->first);
    const double minSize = std::min(W,H);
    const dvec2 normCoordToTexCoordCoefs = (minSize-1) * dvec2(1./W,1./H);
    const dvec2 imageCenterShift = 2. / (minSize-1) * tools_->imageCenterShift(imageTexIt->first);

    const dvec3 viewDir = calcViewDir(pos);

    const dvec3 imageRightDir = normalize(cross(imageCenterDir, imageUpDir));

    const double viewImageCenterDot = dot(viewDir, imageCenterDir);
    const double viewImageCenterCross = length(cross(viewDir, imageCenterDir));
    const double angle = atan(dot(viewDir, imageUpDir), dot(viewDir, imageRightDir));
    // Undistorted distance
    const double ru = distNormalizationCoef * tan(atan(viewImageCenterCross,viewImageCenterDot));

    const double ru2 = ru*ru;
    const double ru3 = ru2*ru;
    const double a = distortionTerm1, b = distortionTerm2, c = distortionTerm3;
    const double distortedR = ru*(a*ru3+b*ru2+c*ru+1-a-b-c);

    const dvec2 centeredTexCoord = normCoordToTexCoordCoefs * (distortedR * dvec2(cos(angle), sin(angle)) + imageCenterShift);
    const dvec2 texCoord = 0.5 + 0.5 * centeredTexCoord;

    const auto texSize = dvec2(W,H);
    const auto result = texCoord*texSize - 0.5;
    return {result.x, result.y};
}

glm::dvec3 ImageCanvas::imagePosToViewDir(QString const& filePath, QPointF const& posInImage) const
{
    const auto imageTexIt = imageTextures_.find(filePath);
    if(imageTexIt == imageTextures_.end())
        return {0,0,0};

    using namespace glm;
    const double W = imageTexIt->second->width();
    const double H = imageTexIt->second->height();
    const dvec3 imageCenterDir = tools_->imageCenterDir(filePath);
    const dvec3 imageUpDir = tools_->imageUpDir(filePath);
    const double imageSmallerSideFoV = tools_->imageSmallerSideFoV(filePath);
    const double distortionTerm1 = tools_->distortionA(filePath);
    const double distortionTerm2 = tools_->distortionB(filePath);
    const double distortionTerm3 = tools_->distortionC(filePath);
    const dvec2 imageCenterShift = tools_->imageCenterShift(filePath);

    return imagePosToViewDir(posInImage, W,H, imageCenterDir, imageUpDir, imageSmallerSideFoV,
                             distortionTerm1, distortionTerm2, distortionTerm3, imageCenterShift);
}

glm::dvec3 ImageCanvas::imagePosToViewDir(QPointF const& posInImage,
                                          const double W, const double H,
                                          const glm::dvec3& imageCenterDir, const glm::dvec3& imageUpDir,
                                          const double imageSmallerSideFoV,
                                          const double distortionTerm1,
                                          const double distortionTerm2,
                                          const double distortionTerm3,
                                          const glm::dvec2& imageCenterShiftPx)
{
    using namespace glm;

    const double distNormalizationCoef = 1. / (std::tan(imageSmallerSideFoV / 2.));
    const double minSize = std::min(W,H);
    const auto texSize = dvec2(W,H);
    const dvec2 normCoordToTexCoordCoefs = (minSize-1) * dvec2(1./W,1./H);
    const dvec2 imageCenterShift = 2. / (minSize-1) * imageCenterShiftPx;

    const dvec2 texCoord = (dvec2(posInImage.x(), posInImage.y()) + 0.5) / texSize;
    const dvec2 centeredTexCoord = (texCoord - 0.5) * 2.;
    const dvec2 cosSinAngle_times_distortedR = centeredTexCoord / normCoordToTexCoordCoefs - imageCenterShift;
    const double distortedR = length(cosSinAngle_times_distortedR);
    const dvec2 cosSinAngle = cosSinAngle_times_distortedR / distortedR;
    const double angle = atan(cosSinAngle.y, cosSinAngle.x);
    const double ru = invertDistortion(distortedR, 1.3 * hypot(W,H)/min(W,H), distortionTerm1, distortionTerm2, distortionTerm3);

    const double angularDistFromCenter = atan(ru/distNormalizationCoef);
    const dvec3 viewDir = mat3(rotate(angle, -imageCenterDir))*mat3(rotate(angularDistFromCenter, -imageUpDir))*imageCenterDir;
    return viewDir;
}

QPointF ImageCanvas::imagePosToScreenNDCPos(QString const& filePath, QPointF const& posInImage) const
{
    const auto viewDir = imagePosToViewDir(filePath, posInImage);
    const auto posOnScreenNDC = viewDirToScreenNDC(viewDir);
    return {posOnScreenNDC.x, posOnScreenNDC.y};
}
