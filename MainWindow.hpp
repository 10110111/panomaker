#pragma once

#include <QMainWindow>

class ImageCanvas;
class ToolsWidget;
class MainWindow : public QMainWindow
{
public:
    MainWindow(QStringList const& files);
protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;
    void handleProjectChange();
private:
    std::vector<QDockWidget*> docks;
    ImageCanvas* canvas=nullptr;
    ToolsWidget* tools=nullptr;
    QString projectFile;
};
