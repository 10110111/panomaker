#pragma once

#include <cmath>
#include <QVector2D>
#include <QVector3D>
#include <QCheckBox>
#include <QDockWidget>
#include "Manipulator.hpp"

class FileList;
class ToolsWidget : public QDockWidget
{
    Q_OBJECT

public:
    struct ImageSettings
    {
        // All angles in degrees
        double smallerSideFoV;
        double distortionA;
        double distortionB;
        double distortionC;
        double imageCenterShiftX;
        double imageCenterShiftY;
        double centerElevation;
        double centerAzimuth;
        double imageRoll;
        double opacity;
    };

public:
    ToolsWidget(FileList* fileList, QWidget* parent=nullptr);
    QStringList filePaths() const;
    QString selectedFilePath() const { return selectedFilePath_; }
    float imageSmallerSideFoV(QString const& filePath) const;
    QVector3D imageCenterDir(QString const& filePath) const;
    QVector3D imageUpDir(QString const& filePath) const;
    float imageRoll(QString const& filePath) const;
    float opacity(QString const& filePath) const;

    float distortionA(QString const& filePath) const;
    float distortionB(QString const& filePath) const;
    float distortionC(QString const& filePath) const;
    QVector2D imageCenterShift(QString const& filePath) const;

    bool horizonLineEnabled() const { return horizonLine_->isChecked(); }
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

signals:
    void settingChanged();
    void projectChanged();
    void fileClicked(QString const& filePath);

private:
    void onFileClicked(QString const& filePath);
    void onFileSelected(QString const& filePath);
    void populatePerFileData();
    void markJustSelectedFile();
    void setImageProp(double ImageSettings::* prop, double value);
    void setImagePropsEnabled(bool enable);

private:
    FileList* fileList_=nullptr;
    Manipulator* centerElevation_=nullptr;
    Manipulator* centerAzimuth_=nullptr;
    Manipulator* imageRoll_=nullptr;
    Manipulator* smallerSideFoV_=nullptr;
    Manipulator* opacity_=nullptr;
    Manipulator* zoomFactor_=nullptr;
    Manipulator* cameraYaw_=nullptr;
    Manipulator* cameraPitch_=nullptr;
    Manipulator* distortionA_=nullptr;
    Manipulator* distortionB_=nullptr;
    Manipulator* distortionC_=nullptr;
    Manipulator* imageCenterShiftX_=nullptr;
    Manipulator* imageCenterShiftY_=nullptr;
    QCheckBox* horizonLine_=nullptr;
    std::map<QString, ImageSettings> perFileData_;
    QString selectedFilePath_;
    bool fileWasJustSelected_ = false;
    bool projectChanged_ = false;
};
