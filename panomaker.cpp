#include <QApplication>
#include "MainWindow.hpp"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("10110111");
    QStringList files;
    for(int n = 1; n < argc; ++n)
        files.push_back(argv[n]);
    MainWindow mainWin(files);
    mainWin.show();
    return app.exec();
}
