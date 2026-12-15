#include <QApplication>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSignalSpy>
#include <QStyleOptionViewItem>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include "core/playlistmodel.h"
#include "ui/icons.h"
#include "ui/playlistitemdelegate.h"
#include "ui/playlistpanel.h"
#include "ui/seekslider.h"
#include "ui/thememanager.h"

class UiComponentsTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void themeModeRoundTrip();
    void themeSwitchingUpdatesPalette();
    void vectorIconsRender();
    void toolButtonIconsHaveCleanAlpha();
    void seekSliderClickSeek();
    void playlistPanelLockAndDocuments();
    void playlistDelegatePaintsCurrentCard();

private:
    ThemeManager::Mode m_originalMode = ThemeManager::Mode::Dark;
};

void UiComponentsTest::initTestCase()
{
    ThemeManager::instance().initialize();
    m_originalMode = ThemeManager::instance().mode();
}

void UiComponentsTest::cleanupTestCase()
{
    ThemeManager::instance().setMode(m_originalMode);
}

void UiComponentsTest::themeModeRoundTrip()
{
    using Mode = ThemeManager::Mode;
    for (Mode mode : {Mode::System, Mode::Dark, Mode::Light}) {
        const QString text = ThemeManager::modeToString(mode);
        QCOMPARE(ThemeManager::modeFromString(text), mode);
    }
    QCOMPARE(ThemeManager::modeFromString(QStringLiteral("unknown"), Mode::Light), Mode::Light);
}

void UiComponentsTest::themeSwitchingUpdatesPalette()
{
    QSignalSpy spy(&ThemeManager::instance(), &ThemeManager::themeChanged);
    ThemeManager::instance().setMode(ThemeManager::Mode::Dark);
    QVERIFY(ThemeManager::instance().isDark());
    QVERIFY(QApplication::palette().color(QPalette::Window).lightness() < 128);

    ThemeManager::instance().setMode(ThemeManager::Mode::Light);
    QVERIFY(!ThemeManager::instance().isDark());
    QVERIFY(QApplication::palette().color(QPalette::Window).lightness() > 128);
    QVERIFY(spy.count() >= 1);
}

void UiComponentsTest::vectorIconsRender()
{
    const Icons::Name all[] = {
        Icons::Name::Play, Icons::Name::Pause, Icons::Name::Previous, Icons::Name::Next,
        Icons::Name::Volume, Icons::Name::Muted, Icons::Name::Fullscreen,
        Icons::Name::ExitFullscreen, Icons::Name::Pin, Icons::Name::PinFilled,
        Icons::Name::Mini, Icons::Name::Lock, Icons::Name::Unlock,
        Icons::Name::Folder, Icons::Name::Video, Icons::Name::Add,
        Icons::Name::More, Icons::Name::Back, Icons::Name::Close
    };
    for (Icons::Name name : all) {
        const QIcon icon = Icons::icon(name, QColor(230, 232, 238));
        const QPixmap pm = icon.pixmap(32, 32);
        QVERIFY(!pm.isNull());
        const QImage img = pm.toImage();
        int minX = img.width(), maxX = -1, minY = img.height(), maxY = -1;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                if (qAlpha(img.pixel(x, y)) > 0) {
                    minX = qMin(minX, x);
                    maxX = qMax(maxX, x);
                    minY = qMin(minY, y);
                    maxY = qMax(maxY, y);
                }
            }
        }
        QVERIFY(maxX >= minX && maxY >= minY);
        // 图标应在至少一个维度上占据目标区域的主要空间（如水平省略号高度天然较小）
        QVERIFY(qMax(maxX - minX + 1, maxY - minY + 1) >= 10);
    }
}

void UiComponentsTest::toolButtonIconsHaveCleanAlpha()
{
    // 回归测试：QStyleSheetStyle 通过 QIconEngine::pixmap() 获取按钮图标，
    // 若未清零透明背景会出现黑底和彩色噪点（分数缩放下尤为明显）。
    QToolButton button;
    button.setIcon(Icons::icon(Icons::Name::Play));
    button.setIconSize({18, 18});
    button.setFixedSize(32, 32);
    button.show();

    const qreal dpr = 1.5;
    const QColor bg(31, 33, 40);
    QPixmap canvas(QSize(48, 48));
    canvas.setDevicePixelRatio(dpr);
    canvas.fill(bg);
    button.render(&canvas);

    const QImage img = canvas.toImage();
    int coloredNoise = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QRgb px = img.pixel(x, y);
            const int a = qAlpha(px);
            if (a > 0 && a < 250
                && (qAbs(qRed(px) - qGreen(px)) > 12 || qAbs(qGreen(px) - qBlue(px)) > 12)) {
                ++coloredNoise;
            }
        }
    }
    QCOMPARE(coloredNoise, 0);
}

void UiComponentsTest::seekSliderClickSeek()
{
    SeekSlider slider;
    slider.setRange(0, 1000);
    slider.setDuration(120.0);
    slider.resize(200, 24);

    QSignalSpy pressedSpy(&slider, &SeekSlider::sliderPressed);
    QSignalSpy movedSpy(&slider, &SeekSlider::sliderMoved);
    QSignalSpy releasedSpy(&slider, &SeekSlider::sliderReleased);

    QTest::mouseClick(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(100, 12));
    QCOMPARE(pressedSpy.count(), 1);
    QVERIFY(movedSpy.count() >= 1);
    QCOMPARE(releasedSpy.count(), 1);
    QVERIFY(qAbs(slider.value() - 500) <= 10);
}

void UiComponentsTest::playlistPanelLockAndDocuments()
{
    PlaylistPanel panel;
    QVector<PlaylistDocument> docs(2);
    docs[0].name = QStringLiteral("默认列表");
    docs[1].name = QStringLiteral("电影");
    panel.setDocuments(docs, 1);
    panel.setLocked(false);
    QVERIFY(!panel.isLocked());
    panel.setLocked(true);
    QVERIFY(panel.isLocked());
    QVERIFY(!panel.goBack());
    QVERIFY(!panel.model()->canGoBack());

    // “…”管理按钮单击应立即弹出包含重命名/删除的菜单
    auto *moreButton = panel.findChild<QToolButton *>(QStringLiteral("playlistMoreButton"));
    QVERIFY(moreButton);
    QCOMPARE(moreButton->popupMode(), QToolButton::InstantPopup);
    QVERIFY(moreButton->menu());
    QCOMPARE(moreButton->menu()->actions().size(), 2);
    QCOMPARE(moreButton->menu()->actions().at(0)->text(), QStringLiteral("重命名当前列表"));
    QCOMPARE(moreButton->menu()->actions().at(1)->text(), QStringLiteral("删除当前列表"));
}

void UiComponentsTest::playlistDelegatePaintsCurrentCard()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.path() + QStringLiteral("/sample.mp4");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("1234567890");
    f.close();

    PlaybackHistoryMap history;
    history[path].duration = 100.0;
    history[path].lastPosition = 40.0;

    PlaylistModel model;
    model.setHistoryStore(&history);
    model.setItems(PlaylistModel::scanDirectoryToJson(temp.path(), false));
    model.setCurrentPath(path);
    QCOMPARE(model.rowCount(), 1);

    PlaylistItemDelegate delegate;
    QStyleOptionViewItem option;
    option.rect = QRect(0, 0, 280, 46);
    option.state = QStyle::State_Enabled | QStyle::State_MouseOver;
    option.palette = QApplication::palette();
    option.font = QApplication::font();

    QImage canvas(280, 46, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    delegate.paint(&painter, option, model.index(0, 0));
    painter.end();

    // 左侧当前播放强调条（x=4, y=23）应绘制为主题蓝色
    const QColor accent = canvas.pixelColor(5, 23);
    QVERIFY(accent.alpha() > 200);
    QVERIFY(accent.blue() > accent.red());
}

QTEST_MAIN(UiComponentsTest)
#include "uicomponents_test.moc"
