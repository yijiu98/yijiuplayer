#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QStandardPaths>
#include <QTest>

#include "ui/mainwindow.h"

#include <clocale>

class MainWindowTest : public QObject
{
    Q_OBJECT
private slots:
    void miniModeAndAlwaysOnTop();
};

void MainWindowTest::miniModeAndAlwaysOnTop()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString settingsPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                 + QStringLiteral("/yijiuplayer.json");
    QFile::remove(settingsPath);

    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QTest::qWait(50);

    auto *menuBar = window.menuBar();
    auto *dock = window.findChild<QDockWidget *>();
    auto *speedCombo = window.findChild<QComboBox *>();
    QVERIFY(menuBar && dock && speedCombo);
    QCOMPARE(menuBar->actions().size(), 3);

    QMenu *viewMenu = menuBar->actions().at(2)->menu();
    QVERIFY(viewMenu);
    QAction *miniAction = viewMenu->actions().at(0);
    QAction *pinAction = viewMenu->actions().at(1);

    miniAction->trigger();
    QVERIFY(miniAction->isChecked());
    QVERIFY(menuBar->isHidden());
    QVERIFY(!dock->isVisible());
    QVERIFY(speedCombo->isHidden());
    QCOMPARE(window.size(), QSize(480, 300));

    // 迷你模式下保存配置时，应记录普通窗口尺寸而不是 480x300
    QVERIFY(QMetaObject::invokeMethod(&window, "saveSettings", Qt::DirectConnection));
    QFile file(settingsPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    QMainWindow restored;
    QVERIFY(restored.restoreGeometry(
        QByteArray::fromBase64(saved.value(QStringLiteral("geometry")).toString().toLatin1())));
    QVERIFY(restored.width() > 600);
    QCOMPARE(restored.height(), 640);

    pinAction->trigger();
    QVERIFY(window.windowFlags() & Qt::WindowStaysOnTopHint);
    QVERIFY(pinAction->isChecked());
    pinAction->trigger();
    QVERIFY(!(window.windowFlags() & Qt::WindowStaysOnTopHint));

    // Esc 退出迷你模式并恢复布局；普通状态下再按 Esc 不应关闭窗口
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!miniAction->isChecked());
    QVERIFY(!menuBar->isHidden());
    QVERIFY(!speedCombo->isHidden());
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!window.isHidden());

    // 最大化状态下进入迷你模式，也必须收缩到 480x300，退出后恢复最大化
    window.showMaximized();
    QTest::qWait(30);
    miniAction->trigger();
    QTest::qWait(50);
    QCOMPARE(window.size(), QSize(480, 300));
    QVERIFY(!(window.windowState() & Qt::WindowMaximized));
    miniAction->trigger();
    QTest::qWait(30);
    QVERIFY(window.windowState() & Qt::WindowMaximized);

    window.close();
    QFile::remove(settingsPath);
}

int main(int argc, char *argv[])
{
    qputenv("LC_NUMERIC", "C");
    setlocale(LC_NUMERIC, "C");
    QApplication app(argc, argv);
    setlocale(LC_NUMERIC, "C");
    app.setApplicationName(QStringLiteral("yijiuplayer"));
    MainWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "mainwindow_test.moc"
