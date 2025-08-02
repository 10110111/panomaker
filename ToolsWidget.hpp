#pragma once

#include <cmath>
#include <QVector2D>
#include <QVector3D>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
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
    float imageSmallerSideFoV(QString const& filePath) const;
    QVector3D imageCenterDir(QString const& filePath) const;
    static QVector3D imageCenterDir(ImageSettings const& data);
    QVector3D imageUpDir(QString const& filePath) const;
    static QVector3D imageUpDir(ImageSettings const& data);
    float imageRoll(QString const& filePath) const;
    float opacity(QString const& filePath) const;
    float brightness(QString const& filePath) const;

    float distortionA(QString const& filePath) const;
    float distortionB(QString const& filePath) const;
    float distortionC(QString const& filePath) const;
    QVector2D imageCenterShift(QString const& filePath) const;
    bool perImageControlsLinked() const;

    std::vector<QPointF> const& controlPoints(QString const& filePath) const;

    bool horizonLineEnabled() const { return horizonLine_->isChecked(); }
    bool textureFilterEnabled() const { return textureFilter_->isChecked(); }
    float zoomFactor() const { return zoomFactor_->value(); }
    float cameraPitch() const { return cameraPitch_->value() * M_PI/180; }
    float cameraYaw() const { return cameraYaw_->value() * M_PI/180; }

    void setCameraPitch(double pitch);
    void setCameraYaw(double yaw);
    void setZoomFactor(double zoom);

    void setImageProps(QStringList const& filePaths, std::vector<ImageSettings> const& props);
    bool saveProject(QString const& path) const;
    bool projectNeedsSaving() const { return projectChanged_; }
    bool fileWasJustSelected() const { return fileWasJustSelected_; }
    bool fileIsChecked(QString const& filePath) const;

    Projection projection() const { return static_cast<Projection>(projection_->currentIndex()); }

signals:
    void settingChanged();
    void projectChanged();
    void fileClicked(QString const& filePath);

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
