#include "app/desktop_session.h"
#include "app/single_instance.h"
#include "app/theme.h"
#include "ui/main_window.h"

#include <QApplication>
#include <cstdio>
#include <cstring>

int main(int argc, char *argv[])
{
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts("attackshark-r1-unofficial " R1_REVISION);
        return 0;
    }
    r1::app::adoptDesktopUserEnvironment();
    r1::app::dropToDesktopUserIfRoot();

    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("attackshark-r1-unofficial"));
    QApplication::setApplicationDisplayName(QStringLiteral("Attack Shark R1 Unofficial"));
    QApplication::setOrganizationName(QStringLiteral("AttackSharkR1Unofficial"));
    QApplication::setDesktopFileName(QStringLiteral("attackshark-r1-unofficial"));
    r1::app::applyApplicationTheme(application);

    r1::app::SingleInstance singleInstance(QStringLiteral("AttackSharkR1Unofficial"));
    if (singleInstance.notifyRunningInstance())
        return 0;

    r1::ui::MainWindow window;
    singleInstance.listen([&window]() {
        window.showNormal();
        window.raise();
        window.activateWindow();
    });
    window.show();
    return application.exec();
}
