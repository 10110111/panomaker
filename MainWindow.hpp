#pragma once

#include <QMainWindow>

class ImageCanvas;
class MainWindow : public QMainWindow
{
public:
    MainWindow(QStringList const& files);
private:
    bool eventFilter(QObject* obj, QEvent* event) override;
private:
    std::vector<QDockWidget*> docks;
    ImageCanvas* canvas=nullptr;
};
