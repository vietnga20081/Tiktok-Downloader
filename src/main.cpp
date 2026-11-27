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
    QApplication::setApplicationVersion("1.1.0");
    QApplication::setOrganizationName("VietTools");
    app.setWindowIcon(QIcon(":/icons/app_icon.png"));

    app.setStyle(QStyleFactory::create("Fusion"));
#if defined(Q_OS_WIN)
    QFont font("Segoe UI", 9);
    app.setFont(font);
#elif !defined(Q_OS_MACOS)
    QFont font = app.font();
    if (font.pointSize() <= 0 || font.pointSize() > 11) {
        font.setPointSize(10);
    }
    app.setFont(font);
#endif

    MainWindow window;
    window.show();
    return app.exec();
}
