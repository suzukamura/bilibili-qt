#include "MainWindow.h"

#include <QApplication>
#include <QGuiApplication>
#include "Theme.h"


int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("BiliBiliQt"));
    QCoreApplication::setApplicationName(QStringLiteral("bili-qt"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.4"));
    QApplication::setApplicationDisplayName(QStringLiteral("bili-qt"));
    QGuiApplication::setDesktopFileName(QStringLiteral("bili-qt"));

    theme::apply(application);

    MainWindow window;
    window.show();
    return application.exec();
}