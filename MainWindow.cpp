#include "MainWindow.hpp"
#include <QScreen>
#include <QSpinBox>
#include <QKeyEvent>
#include <QFileInfo>
#include <QCheckBox>
#include <QStatusBar>
#include <QHBoxLayout>
#include <QDockWidget>
#include <QApplication>
#include <QDoubleSpinBox>
#include "ImageCanvas.hpp"
#include "ToolsWidget.hpp"
#include "FileList.hpp"

MainWindow::MainWindow(QStringList const& files)
{
    statusBar();
    setWindowTitle("PanoMaker");

    const auto fileList = new FileList;
    addDockWidget(Qt::LeftDockWidgetArea, fileList);
    docks.push_back(fileList);
    fileList->addFiles(files);

    const auto tools = new ToolsWidget(fileList);
    addDockWidget(Qt::TopDockWidgetArea, tools);
    docks.push_back(tools);

    canvas = new ImageCanvas(tools);
    const auto cursorLabel = new QLabel("");
    statusBar()->addPermanentWidget(cursorLabel);
    connect(canvas, &ImageCanvas::warning, [this](QString const& w){ statusBar()->showMessage(w); });
    setCentralWidget(canvas);
    resize(qApp->primaryScreen()->size()/1.6);

    canvas->setFocus(Qt::OtherFocusReason);

    connect(tools, &ToolsWidget::settingChanged, canvas, qOverload<>(&QWidget::update));

    qApp->installEventFilter(this);
}

bool MainWindow::eventFilter(QObject*const obj, QEvent*const event)
{
    if(obj == canvas)
        return QObject::eventFilter(obj, event);
    if(qobject_cast<QWidget*>(obj))
        return QObject::eventFilter(obj, event);
    if(event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
        return QObject::eventFilter(obj, event);

    const auto ke = static_cast<QKeyEvent*>(event);
    if(ke->modifiers() & (Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier))
        return QObject::eventFilter(obj, event);

    const auto focusedWidget = qApp->focusWidget();
    const bool focusedWidgetIsSpinBox = qobject_cast<QSpinBox*>(focusedWidget) || qobject_cast<QDoubleSpinBox*>(focusedWidget);

    const auto key = ke->key();
    const bool isAlpha = Qt::Key_A <= key && key <= Qt::Key_Z;
    const bool isFunc  = Qt::Key_F1 <= key && key <= Qt::Key_F35;
    const bool isNavig = key==Qt::Key_PageUp || key==Qt::Key_PageDown || key==Qt::Key_Home || key==Qt::Key_End;
    if(isAlpha || isFunc || (isNavig && !focusedWidgetIsSpinBox))
    {
        qApp->sendEvent(canvas, event);
        return true;
    }

    return QObject::eventFilter(obj, event);
}
