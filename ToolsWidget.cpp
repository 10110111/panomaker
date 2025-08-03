#include "ToolsWidget.hpp"

#include <cmath>
#include <random>
#include <cassert>
#include <glm/glm.hpp>
#include <glm/gtx/transform.hpp>
#include <QFile>
#include <QDebug>
#include <QTimer>
#include <QComboBox>
#include <QTextStream>
#include <QMessageBox>
#include <nlopt.hpp>
#include "ControlPointList.hpp"
#include "DockScrollArea.hpp"
#include "Manipulator.hpp"
#include "ImageCanvas.hpp"
#include "FileList.hpp"
#include "Utils.hpp"

namespace
{

constexpr double degree = M_PI/180;
#define GET_IMAGE_DATA(filePath,whatWeWantFromData,defaultValue)    \
    const auto dataIt = perFileData_.find(filePath);                \
    if(dataIt == perFileData_.end())                                \
    {                                                               \
        qWarning() << "Trying to get " whatWeWantFromData           \
                      " for an unknown file:" << filePath;          \
        return defaultValue;                                        \
    }                                                               \
    auto& data = dataIt->second

Manipulator* addManipulator(QVBoxLayout*const layout,
                            QString const& label, const double min, const double max, const double defaultValue,
                            const int decimalPlaces, QString const& unit="", const bool nonlinearSlider=false)
{
    const auto manipulator=new Manipulator(label, min, max, defaultValue, decimalPlaces, nonlinearSlider);
    layout->addWidget(manipulator);
    if(!unit.isEmpty())
        manipulator->setUnit(unit);
    return manipulator;
}

struct OptimizerFileData
{
    ToolsWidget::ImageSettings settings;
    std::vector<glm::dvec3> controlPointsViewDirs;
};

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

    connect(fileList_, &FileList::fileSelected, this, qOverload<QString const&>(&ToolsWidget::onFileSelected));
    connect(fileList_, &FileList::fileClicked, this, &ToolsWidget::onFileClicked);
    connect(fileList_, &FileList::fileChanged, this, &ToolsWidget::settingChanged);
    connect(controlPointList_, &ControlPointList::needNewPoint, this, &ToolsWidget::addNewControlPoint);
    connect(controlPointList_, &ControlPointList::needToApply, this, &ToolsWidget::applyControlPoints);
    connect(controlPointList_, &ControlPointList::currentPointPosChanged, this, &ToolsWidget::updateCurrentControlPoint);
    connect(controlPointList_, &ControlPointList::currentControlPointChanged, this, &ToolsWidget::settingChanged);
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

void ToolsWidget::onFileSelected(QString const& filePath, const bool selectedByUser)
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
    if(selectedByUser)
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

    controlPointList_->setPoints(data.controlPoints, false);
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

double ToolsWidget::distortionA(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value a", 0);
    return data.distortionA;
}

double ToolsWidget::distortionB(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value b", 0);
    return data.distortionB;
}

double ToolsWidget::distortionC(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "distortion value c", 0);
    return data.distortionC;
}

glm::dvec2 ToolsWidget::imageCenterShift(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image center shift", glm::dvec2(0,0));
    return glm::dvec2(data.imageCenterShiftX, data.imageCenterShiftY);
}

double ToolsWidget::imageSmallerSideFoV(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image smaller side FoV", M_PI/2);
    return degree * data.smallerSideFoV;
}

glm::dvec3 ToolsWidget::imageCenterDir(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image center direction", glm::dvec3(0,0,1));
    return imageCenterDir(data);
}

glm::dvec3 ToolsWidget::imageCenterDir(ImageSettings const& data)
{
    return glm::dvec3(std::cos(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerAzimuth) * std::cos(degree*data.centerElevation),
                     std::sin(degree*data.centerElevation));
}

glm::dvec3 ToolsWidget::imageUpDir(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image up direction", glm::dvec3(0,0,1));
    return imageUpDir(data);
}

glm::dvec3 ToolsWidget::imageUpDir(ImageSettings const& data)
{
	const auto az = degree*data.centerAzimuth;
	const auto el = degree*data.centerElevation;
	// This unrotated direction is just a derivative of imageCenterDir() with respect to elevation
	const auto sinEl = std::sin(el);
	const auto cosEl = std::cos(el);
	const auto cosAz = std::cos(az);
	const auto sinAz = std::sin(az);
	const glm::dvec3 unrotated(-sinEl * cosAz, -sinEl * sinAz, cosEl);
	// The rotated direction that we return is the one that takes imageRoll() into account.
	const glm::dvec3 centerDir(cosEl * cosAz, cosEl * sinAz, sinEl); // same as imageCenterDir(), but reusing sines & cosines
	const glm::dmat3 rotator = glm::rotate(-data.imageRoll * degree, centerDir);
	const glm::dvec3 rotated = rotator * unrotated;
	return rotated;
}

double ToolsWidget::imageRoll(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "image roll", 0);
    return degree*data.imageRoll;
}

double ToolsWidget::opacity(QString const& filePath) const
{
    GET_IMAGE_DATA(filePath, "opacity", 0);
    return data.opacity;
}

double ToolsWidget::brightness(QString const& filePath) const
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

int ToolsWidget::currentControlPoint() const
{
    return controlPointList_->currentItemRow();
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
    controlPointList_->setPoints(dataIt->second.controlPoints, true);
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
    projectChanged_ = true;
    emit projectChanged();
}

double ToolsWidget::funcToMinimize(const unsigned numParams, const double *v, double*, void*const params)
{
    auto& d = *static_cast<std::vector<OptimizerFileData>*>(params);

    const double distortionA       = v[numParams - 6];
    const double distortionB       = v[numParams - 5];
    const double distortionC       = v[numParams - 4];
    const double smallerSideFoV    = v[numParams - 3];
    const double imageCenterShiftX = v[numParams - 2];
    const double imageCenterShiftY = v[numParams - 1];
    using namespace glm;
    unsigned imgN = 0, paramIndex = 0;
    for(auto& data : d)
    {
        if(imgN != 0)
        {
            data.settings.centerElevation = v[paramIndex++];
            data.settings.centerAzimuth = v[paramIndex++];
            data.settings.imageRoll = v[paramIndex++];
        }
        data.settings.distortionA       = distortionA;
        data.settings.distortionB       = distortionB;
        data.settings.distortionC       = distortionC;
        data.settings.smallerSideFoV    = smallerSideFoV;
        data.settings.imageCenterShiftX = imageCenterShiftX;
        data.settings.imageCenterShiftY = imageCenterShiftY;

        const double W = data.settings.width;
        const double H = data.settings.height;
        const dvec3 imageCenterDir = ToolsWidget::imageCenterDir(data.settings);
        const dvec3 imageUpDir = ToolsWidget::imageUpDir(data.settings);
        const double imageSmallerSideFoV = degree * data.settings.smallerSideFoV;
        const double a = data.settings.distortionA;
        const double b = data.settings.distortionB;
        const double c = data.settings.distortionC;
        const dvec2 imageCenterShift = dvec2(data.settings.imageCenterShiftX,
                                             data.settings.imageCenterShiftY);

        auto& viewDirs = data.controlPointsViewDirs;
        int cpN = 0;
        for(const auto& controlPoint : data.settings.controlPoints)
        {
            const int currCPN = cpN;
            ++cpN;
            if(std::isnan(controlPoint.x()) || std::isnan(controlPoint.y()))
            {
                viewDirs[currCPN] = dvec3(NAN, NAN, NAN);
                continue;
            }
            viewDirs[currCPN] = ImageCanvas::imagePosToViewDir(controlPoint, W, H,
                                                               imageCenterDir, imageUpDir,
                                                               imageSmallerSideFoV,
                                                               a, b, c,
                                                               imageCenterShift);
        }
        ++imgN;
    }
    assert(paramIndex + 6 == numParams);

    double error = 0;
    for(unsigned imgA = 0; imgA < d.size(); ++imgA)
    {
        for(unsigned imgB = 0; imgB < imgA; ++imgB)
        {
            const int numCPs = d[imgA].controlPointsViewDirs.size();
            for(int cpN = 0; cpN < numCPs; ++cpN)
            {
                const auto& cpA = d[imgA].controlPointsViewDirs[cpN];
                const auto& cpB = d[imgB].controlPointsViewDirs[cpN];
                if(std::isnan(cpA[0]) || std::isnan(cpB[0]))
                    continue;
                const auto prod = std::atan2(length(cross(cpA, cpB)), dot(cpA, cpB)) / smallerSideFoV;
                error += prod * prod;
            }
        }
    }
    return error;
}

void ToolsWidget::applyControlPoints()
{
    window()->setCursor(Qt::WaitCursor);
    struct CursorRestorer
    {
        ~CursorRestorer()
        {
            mainWin->setCursor(Qt::ArrowCursor);
        }
        CursorRestorer(QWidget* mainWin)
            : mainWin(mainWin)
        {
        }
        QWidget* mainWin;
    } cursorRestorer(window());

    if(perFileData_.empty())
    {
        qWarning() << "applyControlPoints() called with empty per-file data";
        return;
    }
    unsigned numCheckedFiles = 0;
    for(const auto& path : fileList_->filePaths())
        numCheckedFiles += fileIsChecked(path);
    if(numCheckedFiles < 2)
    {
        qWarning() << "applyControlPoints() called with less than two files checked";
        return;
    }

    std::mt19937 mt(std::random_device{}());
    std::uniform_real_distribution<double> dist(0,1);
    const auto rng=[&](){return dist(mt);};

    std::vector<OptimizerFileData> optimData;
    std::vector<double> values;
    std::vector<double> lowerBounds;
    std::vector<double> upperBounds;
    bool firstFile = true;
    for(const auto& [path, data] : perFileData_)
    {
        if(!fileIsChecked(path)) continue;

        const auto dataIt = perFileData_.find(path);
        assert(dataIt != perFileData_.end());
        optimData.push_back({dataIt->second, std::vector<glm::dvec3>(dataIt->second.controlPoints.size())});

        if(firstFile)
        {
            firstFile = false;
            continue;
        }

        lowerBounds.push_back(-90);
        lowerBounds.push_back(-180);
        lowerBounds.push_back(-80);

        upperBounds.push_back(90);
        upperBounds.push_back(180);
        upperBounds.push_back(80);

        values.push_back(std::clamp(data.centerElevation + (rng() - 0.5)*2 * 4*degree,
                                    lowerBounds[values.size()], upperBounds[values.size()]));
        values.push_back(std::clamp(data.centerAzimuth + (rng() - 0.5)*2 * 4*degree,
                                    lowerBounds[values.size()], upperBounds[values.size()]));
        values.push_back(std::clamp(data.imageRoll + (rng() - 0.5)*2 * 4*degree,
                                    lowerBounds[values.size()], upperBounds[values.size()]));
    }
    {
        // FIXME: If we want to support image sets from multiple
        // cameras, this should be moved to the per-file loop.
        lowerBounds.push_back(-0.1);
        lowerBounds.push_back(-0.1);
        lowerBounds.push_back(-0.1);
        lowerBounds.push_back(0.01);
        lowerBounds.push_back(-500);
        lowerBounds.push_back(-500);

        upperBounds.push_back(0.1);
        upperBounds.push_back(0.1);
        upperBounds.push_back(0.1);
        upperBounds.push_back(130);
        upperBounds.push_back(500);
        upperBounds.push_back(500);

        const int numExtraParams = 6;
        const int off = upperBounds.size() - numExtraParams;
        for(int i = 0; i < numExtraParams; ++i)
            values.push_back(rng() * (upperBounds[off + i] - lowerBounds[off + i]) + lowerBounds[off + i]);
    }
    assert(values.size() == upperBounds.size());
    assert(values.size() == lowerBounds.size());

    nlopt::opt minimizer(nlopt::algorithm::LN_NELDERMEAD, values.size());
    minimizer.set_lower_bounds(lowerBounds);
    minimizer.set_upper_bounds(upperBounds);
    minimizer.set_min_objective(funcToMinimize, &optimData);
    minimizer.set_ftol_rel(1e-3);

    std::vector<double> bestValues = values;
    double bestError = INFINITY;

    constexpr int maxIterations = 40;
    for(int attempt = 0; attempt < maxIterations; ++attempt)
    {
        double errorMeasure = INFINITY;
        int result = INT_MIN;
        try
        {
            result = minimizer.optimize(values, errorMeasure);
        }
        catch(const std::exception& ex)
        {
            qCritical() << "NLOpt failed:" << ex.what();
            result = INT_MIN;
        }
        if(result <= 0 || !std::isfinite(errorMeasure))
        {
            qCritical() << "NLOpt failed with result: " << minimizer.get_errmsg();
            continue;
        }

        if(errorMeasure < bestError)
        {
            bestValues = values;
            bestError = errorMeasure;
            qDebug().nospace() << "New best error at attempt " << attempt << ": " << bestError;
        }
    }

    qDebug() << "Found minimum in" << maxIterations << "iterations, error measure:" << bestError;
    emit message(tr("Found minimum, error measure: %1").arg(bestError));
    unsigned n = 0;
    firstFile = true;
    for(auto& [path, data] : perFileData_)
    {
        if(!fileIsChecked(path)) continue;
        if(!firstFile)
        {
            data.centerElevation = bestValues[n++];
            data.centerAzimuth = bestValues[n++];
            data.imageRoll = bestValues[n++];
        }
        data.distortionA       = bestValues[bestValues.size() - 6];
        data.distortionB       = bestValues[bestValues.size() - 5];
        data.distortionC       = bestValues[bestValues.size() - 4];
        data.smallerSideFoV    = bestValues[bestValues.size() - 3];
        data.imageCenterShiftX = bestValues[bestValues.size() - 2];
        data.imageCenterShiftY = bestValues[bestValues.size() - 1];
        firstFile = false;
    }
    onFileSelected(fileList_->currentFilePath());
    projectChanged_ = true;
    emit projectChanged();
    emit settingChanged();
}
