#pragma once

#include <cmath>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <glm/glm.hpp>
#include "Manipulator.hpp"

class FileList;
class ControlPointList;
class ToolsWidget : public QDockWidget
{
    Q_OBJECT

public:
    struct ImageSettings
    {
        // All angles in degrees
        double smallerSideFoV = 70;
        double distortionA = 0;
        double distortionB = 0;
        double distortionC = 0;
        double imageCenterShiftX = 0;
        double imageCenterShiftY = 0;
        double centerElevation = 0;
        double centerAzimuth = 0;
        double imageRoll = 0;
        double opacity = 1;
        double brightness = 1;
        double width = 0;
        double height = 0;
        std::vector<QPointF> controlPoints;
    };

public:
    ToolsWidget(FileList* fileList, ControlPointList* cpList, QWidget* parent=nullptr);

    enum class Projection
    {
        Equirectangular,
        Perspective,
        Fisheye,
    };

    QStringList filePaths() const;
    QString selectedFilePath() const { return selectedFilePath_; }
    double imageSmallerSideFoV(QString const& filePath) const;
    glm::dvec3 imageCenterDir(QString const& filePath) const;
    static glm::dvec3 imageCenterDir(ImageSettings const& data);
    glm::dvec3 imageUpDir(QString const& filePath) const;
    static glm::dvec3 imageUpDir(ImageSettings const& data);
    double imageRoll(QString const& filePath) const;
    double opacity(QString const& filePath) const;
    double brightness(QString const& filePath) const;

    double distortionA(QString const& filePath) const;
    double distortionB(QString const& filePath) const;
    double distortionC(QString const& filePath) const;
    glm::dvec2 imageCenterShift(QString const& filePath) const;
    bool perImageControlsLinked() const;

    std::vector<QPointF> const& controlPoints(QString const& filePath) const;

    bool horizonLineEnabled() const { return horizonLine_->isChecked(); }
    bool textureFilterEnabled() const { return textureFilter_->isChecked(); }
    double zoomFactor() const { return zoomFactor_->value(); }
    double cameraPitch() const { return cameraPitch_->value() * M_PI/180; }
    double cameraYaw() const { return cameraYaw_->value() * M_PI/180; }

    void setCameraPitch(double pitch);
    void setCameraYaw(double yaw);
    void setZoomFactor(double zoom);

    void setImageProps(QStringList const& filePaths, std::vector<ImageSettings> const& props);
    bool saveProject(QString const& path) const;
    bool projectNeedsSaving() const { return projectChanged_; }
    bool fileWasJustSelected() const { return fileWasJustSelected_; }
    bool fileIsChecked(QString const& filePath) const;

    Projection projection() const { return static_cast<Projection>(projection_->currentIndex()); }
    int currentControlPoint() const;

signals:
    void settingChanged();
    void projectChanged();
    void fileClicked(QString const& filePath);
    void message(QString const& message);

private:
    void onFileClicked(QString const& filePath);
    void onFileSelected(QString const& filePath) { onFileSelected(filePath, false); }
    void onFileSelected(QString const& filePath, bool selectedByUser);
    void populatePerFileData();
    void markJustSelectedFile();
    void setImageProp(double ImageSettings::* prop, double value);
    void setImagePropsEnabled(bool enable);
    void addNewControlPoint();
    void updateCurrentControlPoint(int currentIndex, QPointF const&);
    void applyControlPoints();
    static double funcToMinimize(const unsigned n, const double *v, double*, void*const params);

private:
    FileList* fileList_=nullptr;
    ControlPointList* controlPointList_=nullptr;
    Manipulator* centerElevation_=nullptr;
    Manipulator* centerAzimuth_=nullptr;
    Manipulator* imageRoll_=nullptr;
    Manipulator* smallerSideFoV_=nullptr;
    Manipulator* opacity_=nullptr;
    Manipulator* brightness_=nullptr;
    Manipulator* zoomFactor_=nullptr;
    Manipulator* cameraYaw_=nullptr;
    Manipulator* cameraPitch_=nullptr;
    Manipulator* distortionA_=nullptr;
    Manipulator* distortionB_=nullptr;
    Manipulator* distortionC_=nullptr;
    Manipulator* imageCenterShiftX_=nullptr;
    Manipulator* imageCenterShiftY_=nullptr;
    QCheckBox* horizonLine_=nullptr;
    QCheckBox* textureFilter_=nullptr;
    QComboBox* projection_=nullptr;
    std::map<QString, ImageSettings> perFileData_;
    QString selectedFilePath_;
    bool fileWasJustSelected_ = false;
    bool projectChanged_ = false;
};
