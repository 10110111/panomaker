#pragma once

#include <memory>
#include <QString>
#include <QDockWidget>

class QCheckBox;
class QListWidget;
class QListWidgetItem;
class FileList : public QDockWidget
{
    Q_OBJECT
public:
    FileList(QWidget* parent = nullptr);
    QStringList filePaths() const;
    QString currentFilePath() const;
    void addFiles(QStringList const& files);
    bool perImageControlsLinked() const;
    bool isChecked(QString const& filename) const;
signals:
    void fileSelected(QString const& filename);
    void fileClicked(QString const& filename);
    void fileChanged(QString const& filename);
private:
    void onItemClicked(QListWidgetItem* item);
    void onItemSelected();
    int currentItemRow() const;
private:
    QCheckBox* linkPerImageControlsCB_ = nullptr;
    QListWidget* list_ = nullptr;
};
