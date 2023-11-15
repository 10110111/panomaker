#pragma once

#include <memory>
#include <QString>
#include <QDockWidget>
#include <QFileSystemWatcher>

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
signals:
    void fileSelected(QString const& filename);
    void fileClicked(QString const& filename);
private:
    void onItemClicked(QListWidgetItem* item);
    void onItemSelected();
    int currentItemRow() const;
private:
    QListWidget* list_ = nullptr;
};
