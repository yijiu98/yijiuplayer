#include "ui/mainwindow.h"
#include "ui/thememanager.h"

#include <QApplication>
#include <QIcon>
#include <QTimer>

#include <clocale>

int main(int argc, char *argv[])
{
    // libmpv 要求 LC_NUMERIC 为 C（其内部用 C 惯例解析数字）。
    // Qt 6.10+ 的 QApplication 会按环境变量重置 locale，
    // 所以这里在构造前后各设一次，保证 mpv_create 时一定是 C。
    qputenv("LC_NUMERIC", "C");
    setlocale(LC_NUMERIC, "C");

    QApplication app(argc, argv);
    setlocale(LC_NUMERIC, "C");

    app.setApplicationName(QStringLiteral("yijiuplayer"));
    app.setApplicationDisplayName(QStringLiteral("YijiuPlayer"));
    QApplication::setDesktopFileName(QStringLiteral("yijiuplayer"));
    Q_INIT_RESOURCE(resources);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/yijiuplayer.svg")));

    // 在构造主窗口前应用主题，避免启动时先闪一下默认浅色样式
    ThemeManager::instance().initialize();

    MainWindow window;
    window.show();

    // 命令行参数作为要播放的文件（加入列表并播放第一个）
    const QStringList args = app.arguments().mid(1);
    if (!args.isEmpty())
        QTimer::singleShot(0, &window, [&window, args] { window.addPaths(args, true); });

    return app.exec();
}
