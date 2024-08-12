#include "ToolsWidget.hpp"

#include <cmath>
#include <cassert>
#include <glm/glm.hpp>
#include <glm/gtx/transform.hpp>
#include <QFile>
#include <QDebug>
#include <QTimer>
#include <QComboBox>
#include <QTextStream>
#include <QMessageBox>
#include "ControlPointList.hpp"
#include "DockScrollArea.hpp"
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

ToolsWidget::ToolsWidget(FileList* fileList, ControlPointList* cpList, QWidget* parent)
    : QDockWidget(tr("Tools"),parent)
    , fileList_(fileList)
    , controlPointList_(cpList)
{
    const auto mainWidget=new QWidget(this);
    const auto scrollArea=new DockScrollArea;
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameStyle(QFrame::Plain);
    scrollArea->setWidget(mainWidget);
    const auto layout=new QVBoxLayout;
    mainWidget->setLayout(layout);
    setWidget(scrollArea);

    centerElevation_ = addManipulator(layout, tr("Center &elevation"),   -90,  90,  0, 3, u8"\u00b0");
    connect(centerElevation_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::centerElevation, v); });

    centerAzimuth_ = addManipulator(layout, tr("Center &azimuth"),  -180, 180,  0, 3, u8"\u00b0");
    connect(centerAzimuth_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::centerAzimuth, v); });

    imageRoll_ = addManipulator(layout, tr("Image &roll"),  -180, 180,  0, 3, u8"\u00b0");
    connect(imageRoll_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::imageRoll, v); });

    smallerSideFoV_ = addManipulator(layout, tr("Smaller side &FoV"), 0, 179.999, 70, 3, u8"\u00b0");
    connect(smallerSideFoV_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::smallerSideFoV, v); });

    brightness_ = addManipulator(layout, tr("Brigh&tness"), 0, 10, 0, 2);
    connect(brightness_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::brightness, v); });

    opacity_ = addManipulator(layout, tr("&Opacity"), 0, 1, 0, 2);
    connect(opacity_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::opacity, v); });

    zoomFactor_ = addManipulator(layout, tr("&Zoom factor"), 1, 100, 1, 2, "", true);
    connect(zoomFactor_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);

    cameraPitch_ = addManipulator(layout, tr("Camera &pitch"), -90, 90, 0, 2, u8"\u00b0");
    connect(cameraPitch_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);
    cameraYaw_ = addManipulator(layout, tr("Camera ya&w"),-180,180, 0, 2, u8"\u00b0");
    connect(cameraYaw_, &Manipulator::valueChanged, this, &ToolsWidget::settingChanged);

    distortionA_ = addManipulator(layout, tr("Distortion &a"), -0.1,0.1, 0, 7, u8"\u00b0");
    connect(distortionA_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::distortionA, v); });
    distortionB_ = addManipulator(layout, tr("Distortion &b"), -0.1,0.1, 0, 7, u8"\u00b0");
    connect(distortionB_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::distortionB, v); });
    distortionC_ = addManipulator(layout, tr("Distortion &c"), -0.1,0.1, 0, 7, u8"\u00b0");
    connect(distortionC_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::distortionC, v); });
    imageCenterShiftX_ = addManipulator(layout, tr("Center shift &X"), -500,500, 0, 3, " px");
    connect(imageCenterShiftX_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::imageCenterShiftX, v); });
    imageCenterShiftY_ = addManipulator(layout, tr("Center shift &Y"), -500,500, 0, 3, " px");
    connect(imageCenterShiftY_, &Manipulator::valueChanged, this, [this](const double v)
            { setImageProp(&ImageSettings::imageCenterShiftY, v); });

    horizonLine_ = new QCheckBox(tr("Show &horizon line"));
    connect(horizonLine_, &QCheckBox::stateChanged, this, &ToolsWidget::settingChanged);
    layout->addWidget(horizonLine_);

    textureFilter_ = new QCheckBox(tr("Texture f&ilter"));
    textureFilter_->setChecked(true);
    connect(textureFilter_, &QCheckBox::stateChanged, this, &ToolsWidget::settingChanged);
    layout->addWidget(textureFilter_);

    {
        projection_ = new QComboBox;
        projection_->addItem(tr("Equirectangular"));
        projection_->addItem(tr("Perspective"));
        projection_->addItem(tr("Fisheye"));
        projection_->setCurrentIndex(static_cast<int>(Projection::Equirectangular));
        projection_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        connect(projection_, qOverload<int>(&QComboBox::currentIndexChanged), this, &ToolsWidget::settingChanged);
        const auto hbox=new QHBoxLayout;
        const auto label=new QLabel(tr("Projection"));
        label->setBuddy(projection_);
        hbox->addWidget(label);
        hbox->addWidget(projection_);
        layout->addLayout(hbox);
    }

    layout->addStretch();
    setImagePropsEnabled(false);

    connect(fileList_, &FileList::fileSelected, this, &ToolsWidget::onFileSelected);
    connect(fileList_, &FileList::fileClicked, this, &ToolsWidget::onFileClicked);
    connect(fileList_, &FileList::fileChanged, this, &ToolsWidget::settingChanged);
    connect(controlPointList_, &ControlPointList::needNewPoint, this, &ToolsWidget::addNewControlPoint);
    connect(controlPointList_, &ControlPointList::currentPointPosChanged, this, &ToolsWidget::updateCurrentControlPoint);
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
                   << " smallerSideFoV " << data.second.smallerSideFoV << "\n"
                   << " distortionA " << data.second.distortionA << "\n"
                   << " distortionB " << data.second.distortionB << "\n"
                   << " distortionC " << data.second.distortionC << "\n"
                   << " imageCenterShiftX " << data.second.imageCenterShiftX << "\n"
                   << " imageCenterShiftY " << data.second.imageCenterShiftY << "\n"
                   << " centerElevation " << data.second.centerElevation << "\n"
                   << " centerAzimuth " << data.second.centerAzimuth << "\n"
                   << " imageRoll " << data.second.imageRoll << "\n"
                   << " brightness " << data.second.brightness << "\n"
                   << " opacity " << data.second.opacity << "\n";
            for(unsigned n = 0; n < data.second.controlPoints.size(); ++n)
            {
                stream << " controlPoint[" << n << "] "
                       << data.second.controlPoints[n].x() << ","
                       << data.second.controlPoints[n].y() << "\n";
            }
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
    smallerSideFoV_->setEnabled(enable);
    distortionA_->setEnabled(enable);
    distortionB_->setEnabled(enable);
    distortionC_->setEnabled(enable);
    imageCenterShiftX_->setEnabled(enable);
    imageCenterShiftY_->setEnabled(enable);
    brightness_->setEnabled(enable);
    opacity_->setEnabled(enable);
    controlPointList_->setEnabled(enable);
}

QStringList ToolsWidget::filePaths() const
{
    return fileList_->filePaths();
}

bool ToolsWidget::perImageControlsLinked() const
{
    return fileList_->perImageControlsLinked();
}

std::vector<QPointF> const& ToolsWidget::controlPoints(QString const& filePath) const
{
    static const std::vector<QPointF> empty;
    GET_IMAGE_DATA(filePath, "control point", empty);
    return data.controlPoints;
}

void ToolsWidget::markJustSelectedFile()
{
    fileWasJustSelected_ = true;
    QTimer::singleShot(300, [this]{ fileWasJustSelected_ = false; emit settingChanged(); });
}

void ToolsWidget::onFileSelected(QString const& filePath)
{
    const auto dataIt = perFileData_.find(filePath);
    if(dataIt == perFileData_.end())
    {
        qWarning() << "An unknown file was selected:" << filePath;
        setImagePropsEnabled(false);
        selectedFilePath_ = QString();
        return;
    }

    selectedFilePath_ = filePath;
    markJustSelectedFile();

    const auto& data = dataIt->second;
    {
        QSignalBlocker bCE(centerElevation_);
        QSignalBlocker bCA(centerAzimuth_);
        QSignalBlocker bIR(imageRoll_);
        QSignalBlocker bSSFV(smallerSideFoV_);
        QSignalBlocker bDA(distortionA_);
        QSignalBlocker bDB(distortionB_);
        QSignalBlocker bDC(distortionC_);
        QSignalBlocker bICSX(imageCenterShiftX_);
        QSignalBlocker bICSY(imageCenterShiftY_);
        QSignalBlocker bO(opacity_);
        QSignalBlocker bB(brightness_);
        centerElevation_->setValue(data.centerElevation);
        centerAzimuth_->setValue(data.centerAzimuth);
        imageRoll_->setValue(data.imageRoll);
        smallerSideFoV_->setValue(data.smallerSideFoV);
        distortionA_->setValue(data.distortionA);
        distortionB_->setValue(data.distortionB);
        distortionC_->setValue(data.distortionC);
        imageCenterShiftX_->setValue(data.imageCenterShiftX);
        imageCenterShiftY_->setValue(data.imageCenterShiftY);
        opacity_->setValue(data.opacity);
        brightness_->setValue(data.brightness);
    }
    setImagePropsEnabled(true);

    controlPointList_->setPoints(data.controlPoints);
    emit settingChanged();
}

void ToolsWidget::onFileClicked(QString const& filePath)
{
    const auto currentFilePath = fileList_->currentFilePath();
    if(currentFilePath == filePath)
    {
        markJustSelectedFile();
        emit settingChanged();
    }
}

void ToolsWidget::populatePerFileData()
{
    perFileData_.clear();
    for(const auto& file : fileList_->filePaths())
    {
        ImageSettings settings;
        perFileData_.emplace(file, settings);
    }
}

void ToolsWidget::setImageProp(double ImageSettings::*const prop, const double value)
{
    const auto set = [this,prop](const auto& dataIt, const double value)
    {
        auto& data = dataIt->second;
        data.*prop = value;

        projectChanged_ = true;
        emit projectChanged();
        emit settingChanged();
    };

    if(perImageControlsLinked())
    {
        for(auto& item : perFileData_)
            set(&item, value);
    }
    else
    {
        const auto filePath = fileList_->currentFilePath();
        const auto dataIt = perFileData_.find(filePath);
        if(dataIt == perFileData_.end())
        {
            qWarning() << "Editing an unknown file:" << filePath;
            setImagePropsEnabled(false);
            return;
        }
        set(dataIt, value);
    }
}

float ToolsWidget::distortionA(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value a", 0);
    return data.distortionA;
}

float ToolsWidget::distortionB(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value b", 0);
    return data.distortionB;
}

float ToolsWidget::distortionC(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value c", 0);
    return data.distortionC;
}

QVector2D ToolsWidget::imageCenterShift(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image center shift", QVector2D(0,0));
    return QVector2D(data.imageCenterShiftX, data.imageCenterShiftY);
}

float ToolsWidget::imageSmallerSideFoV(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image smaller side FoV", M_PI/2);
    return degree * data.smallerSideFoV;
}

QVector3D ToolsWidget::imageCenterDir(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image center direction", QVector3D(0,0,1));
    return QVector3D(std::cos(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerElevation));
}

QVector3D ToolsWidget::imageUpDir(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image up direction", QVector3D(0,0,1));

	const auto az = degree*data.centerAzimuth;
	const auto el = degree*data.centerElevation;
	// This unrotated direction is just a derivative of imageCenterDir() with respect to elevation
	const auto sinEl = std::sin(el);
	const auto cosEl = std::cos(el);
	const auto cosAz = std::cos(az);
	const auto sinAz = std::sin(az);
	const glm::vec3 unrotated(-sinEl * cosAz, -sinEl * sinAz, cosEl);
	// The rotated direction that we return is the one that takes imageRoll() into account.
	const glm::vec3 centerDir(cosEl * cosAz, cosEl * sinAz, sinEl); // same as imageCenterDir(), but reusing sines & cosines
	const glm::mat3 rotator = glm::rotate(-imageRoll(filePath), centerDir);
	const glm::vec3 rotated = rotator * unrotated;
	return QVector3D(rotated[0], rotated[1], rotated[2]);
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

float ToolsWidget::brightness(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "brightness", 0);
    return data.brightness;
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

bool ToolsWidget::fileIsChecked(QString const& filePath) const
{
    return fileList_->isChecked(filePath);
}

void ToolsWidget::addNewControlPoint()
{
    if(selectedFilePath_.isEmpty())
    {
        qWarning() << "New control point requested, but not file is selected";
        return;
    }

    for(auto& data : perFileData_)
        data.second.controlPoints.emplace_back(NAN,NAN);

    const auto dataIt = perFileData_.find(selectedFilePath_);
    if(dataIt == perFileData_.end())
    {
        qWarning() << "Selected file path doesn't exist in per-file data";
        return;
    }
    controlPointList_->setPoints(dataIt->second.controlPoints);
    projectChanged_ = true;
    emit projectChanged();
}

void ToolsWidget::updateCurrentControlPoint(const int currentIndex, QPointF const& pos)
{
    const auto dataIt = perFileData_.find(selectedFilePath_);
    if(dataIt == perFileData_.end())
    {
        qWarning() << "Selected file path doesn't exist in per-file data";
        return;
    }
    dataIt->second.controlPoints[currentIndex] = pos;
    emit settingChanged();
}
