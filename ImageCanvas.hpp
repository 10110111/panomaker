#pragma once

#include <map>
#include <memory>
#include <QImage>
#include <QFuture>
#include <QOpenGLWidget>
#include <QOpenGLTexture>
#include <QOpenGLShaderProgram>
#include <QOpenGLFunctions_3_3_Core>
#include "ToolsWidget.hpp"

class ImageCanvas : public QOpenGLWidget, public QOpenGLFunctions_3_3_Core
{
    Q_OBJECT
    ToolsWidget* tools_;
public:
    ImageCanvas(ToolsWidget* tools, QWidget* parent=nullptr);
    ~ImageCanvas();

signals:
    void warning(QString const&);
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

private:
    std::map<QString, std::unique_ptr<QOpenGLTexture>> imageTextures_;
    GLuint vao_=0;
    GLuint vbo_=0;
    QOpenGLShaderProgram displayProgram_;
};
