#include "ToolsWidget.hpp"

#include <cmath>
#include <cassert>
#include <QFile>
#include <QDebug>
#include <QTextStream>
#include <QMessageBox>
#include "Manipulator.hpp"
#include "FileList.hpp"

static constexpr double degree = M_PI/180;
#define GET_IMAGE_DATA(filePath,whatWeWantFromData,defaultValue)                                    \
    const auto dataIt = perFileData_.find(filePath);                                                \
    if(dataIt == perFileData_.end())                                                                \
    {                                                                                               \
        qWarning() << "Trying to get " whatWeWantFromData " for an unknown file:" << filePath;      \
        return defaultValue;                                                                        \
    }                                                                                               \
    auto& data = dataIt->second

static Manipulator* addManipulator(QVBoxLayout*const layout,
                                   QString const& label, const double min, const double max, const double defaultValue,
                                   const int decimalPlaces, QString const& unit="", const bool nonlinearSlider=false)
{
    const auto manipulator=new Manipulator(label, min, max, defaultValue, decimalPlaces, nonlinearSlider);
    layout->addWidget(manipulator);
    if(!unit.isEmpty())
        manipulator->setUnit(unit);
    return manipulator;
}

ToolsWidget::ToolsWidget(FileList* fileList, QWidget* parent)
    : QDockWidget(tr("Tools"),parent)
    , fileList_(fileList)
{
    const auto mainWidget=new QWidget(this);
    const auto layout=new QVBoxLayout;
    mainWidget->setLayout(layout);
    setWidget(mainWidget);

    centerElevation_ = addManipulator(layout, tr("Center &elevation"),   -90,  90,  0, 3, u8"\u00b0");
    connect(centerElevation_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::centerElevation, v);
                emit settingChanged();
            });

    centerAzimuth_ = addManipulator(layout, tr("Center &azimuth"),  -180, 180,  0, 3, u8"\u00b0");
    connect(centerAzimuth_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::centerAzimuth, v);
                emit settingChanged();
            });

    imageRoll_ = addManipulator(layout, tr("Image &roll"),  -180, 180,  0, 3, u8"\u00b0");
    connect(imageRoll_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::imageRoll, v);
                emit settingChanged();
            });

    horizontalFoV_ = addManipulator(layout, tr("Horizontal &FoV"), 0.001, 180, 0, 3, u8"\u00b0");
    connect(horizontalFoV_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::horizontalFoV, v);
                emit settingChanged();
            });

    verticalFoV_ = addManipulator(layout, tr("Vertical Fo&V"), 0.001, 180, 0, 3, u8"\u00b0");
    connect(verticalFoV_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::verticalFoV, v);
                emit settingChanged();
            });

    opacity_ = addManipulator(layout, tr("&Opacity"), 0, 1, 0, 2);
    connect(opacity_, &Manipulator::valueChanged, this, [this](const double v)
            {
                setImageProp(&ImageSettings::opacity, v);
                emit settingChanged();
            });

    zoomFactor_ = addManipulator(layout, tr("&Zoom factor"), 1, 100, 1, 2, "", true);
    connect(zoomFactor_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);

    cameraPitch_ = addManipulator(layout, tr("Camera &pitch"), -90, 90, 0, 2, u8"\u00b0");
    connect(cameraPitch_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);
    cameraYaw_ = addManipulator(layout, tr("Camera &yaw"),-180,180, 0, 2, u8"\u00b0");
    connect(cameraYaw_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);

    horizonLine_ = new QCheckBox(tr("Show &horizon line"));
    connect(horizonLine_, &QCheckBox::stateChanged, this, &ToolsWidget::settingChanged);
    layout->addWidget(horizonLine_);

    layout->addStretch();
    setImagePropsEnabled(false);

    connect(fileList_, &FileList::fileSelected, this, &ToolsWidget::onFileSelected);
    populatePerFileData();
}

void ToolsWidget::setImageProps(QStringList const& filePaths, std::vector<ImageSettings> const& props)
{
    assert(unsigned(filePaths.size()) == props.size());
    perFileData_.clear();
    for(int n = 0; n < filePaths.size(); ++n)
        perFileData_.emplace(filePaths[n], props[n]);
}

bool ToolsWidget::saveProject(QString const& path) const
{
    QFile file(path);
    if(!file.open(QFile::WriteOnly))
    {
        QMessageBox::critical(const_cast<ToolsWidget*>(this), QObject::tr("Failure saving project"),
                              QObject::tr("Failed to open project file for writing:\n%1").arg(file.errorString()));
        return false;
    }

    {
        QTextStream stream(&file);
        for(const auto& data : perFileData_)
        {
            stream << "file " << data.first << "\n"
                   << " horizontalFoV " << data.second.horizontalFoV << "\n"
                   << " verticalFoV " << data.second.verticalFoV << "\n"
                   << " centerElevation " << data.second.centerElevation << "\n"
                   << " centerAzimuth " << data.second.centerAzimuth << "\n"
                   << " imageRoll " << data.second.imageRoll << "\n"
                   << " opacity " << data.second.opacity << "\n";
        }
    }

    if(!file.flush())
    {
        QMessageBox::critical(const_cast<ToolsWidget*>(this), QObject::tr("Failure saving project"),
                              QObject::tr("Failed to write project:\n%1").arg(file.errorString()));
        return false;
    }
    return true;
}

void ToolsWidget::setImagePropsEnabled(const bool enable)
{
    centerElevation_->setEnabled(enable);
    centerAzimuth_->setEnabled(enable);
    imageRoll_->setEnabled(enable);
    horizontalFoV_->setEnabled(enable);
    verticalFoV_->setEnabled(enable);
    opacity_->setEnabled(enable);
}

QStringList ToolsWidget::filePaths() const
{
    return fileList_->filePaths();
}

void ToolsWidget::onFileSelected(QString const& filePath)
{
    const auto dataIt = perFileData_.find(filePath);
    if(dataIt == perFileData_.end())
    {
        qWarning() << "An unknown file was selected:" << filePath;
        setImagePropsEnabled(false);
        return;
    }

    const auto& data = dataIt->second;
    {
        QSignalBlocker bCE(centerElevation_);
        QSignalBlocker bCA(centerAzimuth_);
        QSignalBlocker bIR(imageRoll_);
        QSignalBlocker bHFV(horizontalFoV_);
        QSignalBlocker bVFV(verticalFoV_);
        QSignalBlocker bO(opacity_);
        centerElevation_->setValue(data.centerElevation);
        centerAzimuth_->setValue(data.centerAzimuth);
        imageRoll_->setValue(data.imageRoll);
        horizontalFoV_->setValue(data.horizontalFoV);
        verticalFoV_->setValue(data.verticalFoV);
        opacity_->setValue(data.opacity);
    }
    setImagePropsEnabled(true);
}

void ToolsWidget::populatePerFileData()
{
    perFileData_.clear();
    for(const auto& file : fileList_->filePaths())
    {
        ImageSettings settings{};
        settings.horizontalFoV = 90; // FIXME: take the value from EXIF
        settings.verticalFoV = 70; // FIXME: take the value from EXIF
        settings.opacity = 1;
        perFileData_.emplace(file, settings);
    }
}

void ToolsWidget::setImageProp(double ImageSettings::*const prop, const double value)
{
    const auto filePath = fileList_->currentFilePath();
    const auto dataIt = perFileData_.find(filePath);
    if(dataIt == perFileData_.end())
    {
        qWarning() << "Editing an unknown file:" << filePath;
        setImagePropsEnabled(false);
        return;
    }

    auto& data = dataIt->second;
    data.*prop = value;

    projectChanged_ = true;
    emit projectChanged();
}

QVector2D ToolsWidget::imageFoV(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image FoV", QVector2D(M_PI/2,M_PI/2));
    return QVector2D(degree * data.horizontalFoV, degree * data.verticalFoV);
}

QVector3D ToolsWidget::imageCenterDir(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image center direction", QVector3D(0,0,1));
    return QVector3D(std::cos(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerElevation));
}

float ToolsWidget::imageRoll(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image roll", 0);
    return degree*data.imageRoll;
}

float ToolsWidget::opacity(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "opacity", 0);
    return data.opacity;
}

void ToolsWidget::setCameraPitch(const double pitch)
{
    QSignalBlocker block(cameraPitch_);
    cameraPitch_->setValue(pitch/degree);
}

void ToolsWidget::setCameraYaw(const double yaw)
{
    QSignalBlocker block(cameraYaw_);
    cameraYaw_->setValue(yaw/degree);
}

void ToolsWidget::setZoomFactor(const double zoom)
{
    zoomFactor_->setValue(zoom);
}
