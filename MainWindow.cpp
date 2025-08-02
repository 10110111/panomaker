#include "MainWindow.hpp"
#include <QFile>
#include <QScreen>
#include <QSpinBox>
#include <QKeyEvent>
#include <QFileInfo>
#include <QCheckBox>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QHBoxLayout>
#include <QDockWidget>
#include <QImageReader>
#include <QApplication>
#include <QDoubleSpinBox>
#include "ControlPointList.hpp"
#include "ImageCanvas.hpp"
#include "ToolsWidget.hpp"
#include "FileList.hpp"

namespace
{

const QString appName = "PanoMaker";

struct Project
{
    QStringList filePaths;
    std::vector<ToolsWidget::ImageSettings> perImageData;
    bool empty() const { return filePaths.isEmpty(); }
};

Project parseProject(QWidget* parent, QString const& filePath)
{
    QFile file(filePath);
    if(!file.open(QFile::ReadOnly))
    {
        QMessageBox::critical(parent, QObject::tr("Failed to open file"),
                              QObject::tr("Failed to open project file:\n%1").arg(file.errorString()));
        qApp->exit(1);
    }
    Project project;
    QTextStream stream(&file);
    try
    {
        int lineNum = 1;
        for(auto line = stream.readLine(); !line.isNull(); line = stream.readLine(), ++lineNum)
        {
            if(line.startsWith("file "))
            {
                const auto path = line.mid(5);
                project.filePaths.push_back(path);
                project.perImageData.push_back({});
                QImageReader reader(project.filePaths.back());
                if(!reader.canRead())
                {
                    throw std::runtime_error(QString("Can't read file %1: %2")
                                                .arg(path).arg(reader.errorString()).toStdString());
                }
                project.perImageData.back().width = reader.size().width();
                project.perImageData.back().height = reader.size().height();
                continue;
            }
            if(project.filePaths.size() == 0)
                throw std::runtime_error(QString("Unexpected non-file line %1").arg(lineNum).toStdString());

            auto& img = project.perImageData.back();

            bool ok = false;
            if(line.startsWith(" smallerSideFoV "))
            {
                img.smallerSideFoV = line.mid(sizeof " smallerSideFoV " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad smallerSideFoV entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" distortionA "))
            {
                img.distortionA = line.mid(sizeof " distortionA " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad distortionA entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" distortionB "))
            {
                img.distortionB = line.mid(sizeof " distortionB " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad distortionB entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" distortionC "))
            {
                img.distortionC = line.mid(sizeof " distortionC " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad distortionC entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" imageCenterShiftX "))
            {
                img.imageCenterShiftX = line.mid(sizeof " imageCenterShiftX " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad imageCenterShiftX entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" imageCenterShiftY "))
            {
                img.imageCenterShiftY = line.mid(sizeof " imageCenterShiftY " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad imageCenterShiftY entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" centerElevation "))
            {
                img.centerElevation = line.mid(sizeof " centerElevation " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad centerElevation entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" centerAzimuth "))
            {
                img.centerAzimuth = line.mid(sizeof " centerAzimuth " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad centerAzimuth entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" imageRoll "))
            {
                img.imageRoll = line.mid(sizeof " imageRoll " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad imageRoll entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" brightness "))
            {
                img.brightness = line.mid(sizeof " brightness " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad brightness entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            if(line.startsWith(" opacity "))
            {
                img.opacity = line.mid(sizeof " opacity " - 1).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Bad opacity entry for file %1 at line %2")
                                                 .arg(project.filePaths.back()).arg(lineNum).toStdString());
                continue;
            }
            const QRegularExpression controlPointRegex(" controlPoint\\[([0-9]+)\\] ([0-9.]+|nan),([0-9.]+|nan)");
            if(const auto match = controlPointRegex.match(line); match.hasMatch())
            {
                const auto idx = match.captured(1).toInt(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Failed to parse control point index for line \"%1\"")
                                                 .arg(line).toStdString());

                const auto x = match.captured(2).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Failed to parse control point X coordinate for line \"%1\"")
                                                 .arg(line).toStdString());

                const auto y = match.captured(3).toDouble(&ok);
                if(!ok)
                    throw std::runtime_error(QString("Failed to parse control point Y coordinate for line \"%1\"")
                                                 .arg(line).toStdString());

                if(img.controlPoints.size() < idx+1u)
                    img.controlPoints.resize(idx+1u);
                img.controlPoints[idx] = QPointF(x,y);
            }
        }
    }
    catch(std::exception const& ex)
    {
        QMessageBox::critical(parent, QObject::tr("Failed to parse project file"), ex.what());
        qApp->exit(1);
    }
    return project;
}

}

MainWindow::MainWindow(QStringList const& files)
{
    statusBar();
    setWindowTitle(appName);

    Project project;
    if(files.size() == 1 && files[0].endsWith(".panoproj"))
        project = parseProject(this, files[0]);
    if(!project.empty())
    {
        projectFile = files[0];
        setWindowTitle(QFileInfo(projectFile).fileName() + " - " + appName);
    }

    const auto fileList = new FileList;
    addDockWidget(Qt::LeftDockWidgetArea, fileList);
    docks.push_back(fileList);
    fileList->addFiles(project.empty() ? files : project.filePaths);

    const auto controlPointList = new ControlPointList;
    addDockWidget(Qt::RightDockWidgetArea, controlPointList);
    docks.push_back(controlPointList);

    tools = new ToolsWidget(fileList, controlPointList);
    if(!project.empty())
        tools->setImageProps(project.filePaths, project.perImageData);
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
    connect(tools, &ToolsWidget::projectChanged, this, &MainWindow::handleProjectChange);
    connect(tools, &ToolsWidget::message, [this](QString const& w){ statusBar()->showMessage(w); });
    connect(canvas, &ImageCanvas::pointMarked, controlPointList, &ControlPointList::setCurrentPointPos);

    qApp->installEventFilter(this);
}

void MainWindow::handleProjectChange()
{
    if(projectFile.isNull()) return;
    setWindowTitle(QFileInfo(projectFile).fileName() + "* - " + appName);
}

void MainWindow::closeEvent(QCloseEvent*const event)
{
    if(!tools->projectNeedsSaving())
    {
        event->accept();
        return;
    }

    const auto ret = QMessageBox::question(this, tr("Save Changes"),
                                           projectFile.isEmpty() ? tr("Save project?")
                                                                 : tr("Save changes to %1?").arg(QFileInfo(projectFile).fileName()),
                                           QMessageBox::Yes|QMessageBox::No|QMessageBox::Cancel, QMessageBox::Yes);
    switch(ret)
    {
    case QMessageBox::Yes:
    {
        if(!projectFile.isEmpty())
        {
            if(!tools->saveProject(projectFile))
            {
                QMessageBox::critical(this, tr("Failed to save project"),
                                      tr("Failed to saved project to %1").arg(projectFile));
                event->ignore();
                break;
            }
            else
            {
                event->accept();
                break;
            }
        }

        const auto path = QFileDialog::getSaveFileName(this, tr("Save project"), {},
                                                       "PanoMaker projects (*.panoproj)");
        if(path.isNull())
        {
            event->ignore();
            break;
        }
        if(!tools->saveProject(path))
        {
            event->ignore();
            break;
        }
        event->accept();
        break;
    }
    case QMessageBox::No:
        event->accept();
        break;
    default:
        event->ignore();
        break;
    }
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
