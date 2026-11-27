#include "MainWindow.h"

#include <QApplication>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    Q_INIT_RESOURCE(app_embedded);

    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    QApplication::setApplicationName("TikTok Downloader");
    QApplication::setApplicationVersion("1.0.0");
    QApplication::setOrganizationName("VietTools");
    app.setWindowIcon(QIcon(":/icons/app_icon.png"));

    app.setStyle(QStyleFactory::create("Fusion"));
    QFont font("Segoe UI", 9);
    app.setFont(font);

    MainWindow window;
    window.show();
    return app.exec();
}
