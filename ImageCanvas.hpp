#pragma once

#include <map>
#include <memory>
#include <QImage>
#include <QFuture>
#include <QOpenGLWidget>
#include <QOpenGLTexture>
#include <QOpenGLShaderProgram>
#include <QOpenGLFunctions_3_3_Core>
#include <glm/glm.hpp>
#include "ToolsWidget.hpp"

class ImageCanvas : public QOpenGLWidget, public QOpenGLFunctions_3_3_Core
{
    Q_OBJECT
    ToolsWidget* tools_;
public:
    ImageCanvas(ToolsWidget* tools, QWidget* parent=nullptr);
    ~ImageCanvas();
    static glm::dvec3 imagePosToViewDir(QPointF const& posInImage,
                                        double W, double H,
                                        const glm::dvec3& imageCenterDir, const glm::dvec3& imageUpDir,
                                        double imageSmallerSideFoV, double distortionTerm1,
                                        double distortionTerm2, double distortionTerm3,
                                        const glm::dvec2& imageCenterShiftPx);

signals:
    void warning(QString const&);
    void pointMarked(QPointF const&);
protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
private:
    enum class DragMode
    {
        None,
        Camera,
    } dragMode_=DragMode::None;
    int prevMouseX_, prevMouseY_;

    void setupBuffers();
    void setupShaders();
    void setDragMode(DragMode mode, int x=0, int y=0) { dragMode_=mode; prevMouseX_=x; prevMouseY_=y; }
    QPointF screenPosToCurrentImagePos(QPointF const& pos) const;
    QPointF imagePosToScreenNDCPos(QString const& filePath, QPointF const& posInImage) const;
    glm::dvec3 imagePosToViewDir(QString const& filePath, QPointF const& posInImage) const;
    glm::dvec3 calcViewDir(QPointF const& position) const;
    glm::dvec2 viewDirToScreenNDC(glm::dvec3 const& viewDir) const;

private:
    std::map<QString, std::unique_ptr<QOpenGLTexture>> imageTextures_;
    GLuint vao_=0;
    GLuint vbo_=0;
    QOpenGLShaderProgram displayProgram_;
    QOpenGLShaderProgram controlPointMarkerProgram_;
    std::unique_ptr<QOpenGLTexture> controlPointMarkerTexture_;
};
