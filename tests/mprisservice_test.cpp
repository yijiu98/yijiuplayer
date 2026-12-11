#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QSignalSpy>
#include <QTest>

#include "core/mprisservice.h"

class MprisServiceTest : public QObject
{
    Q_OBJECT
private slots:
    void safeWithoutBusOrWithBus();
    void dbusRoundTrip();
};

void MprisServiceTest::safeWithoutBusOrWithBus()
{
    MprisService service;
    service.setPlaybackStatus(QStringLiteral("Playing"));
    service.setMetadata(QStringLiteral("示例视频"), QStringLiteral("file:///tmp/demo.mp4"));
    service.setDuration(60000000);
    service.setPosition(12000000);
    service.notifySeeked(15000000);
    service.setVolume(0.5);
    service.setRate(1.5);
    service.setFullscreen(true);
    service.setCanGoNext(true);
    service.setCanGoPrevious(true);
    service.clearMetadata();
    service.setPlaybackStatus(QStringLiteral("Stopped"));
    QVERIFY(true);
}

void MprisServiceTest::dbusRoundTrip()
{
    if (!QDBusConnection::sessionBus().isConnected())
        QSKIP("No D-Bus session bus available");

    MprisService service;
    if (!service.isRegistered())
        QSKIP("MPRIS service could not register on this bus");

    QDBusInterface player(service.serviceName(),
                          QStringLiteral("/org/mpris/MediaPlayer2"),
                          QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          QDBusConnection::sessionBus());
    QVERIFY(player.isValid());

    QDBusInterface root(service.serviceName(),
                        QStringLiteral("/org/mpris/MediaPlayer2"),
                        QStringLiteral("org.mpris.MediaPlayer2"),
                        QDBusConnection::sessionBus());
    QCOMPARE(root.property("Identity").toString(), QString("YijiuPlayer"));
    QCOMPARE(root.property("DesktopEntry").toString(), QString("yijiuplayer"));

    service.setMetadata(QStringLiteral("测试集"), QStringLiteral("file:///tmp/ep1.mp4"));
    service.setDuration(120000000);
    const QVariantMap metadata = player.property("Metadata").toMap();
    QCOMPARE(metadata.value(QStringLiteral("xesam:title")).toString(), QString("测试集"));
    QCOMPARE(metadata.value(QStringLiteral("mpris:length")).toLongLong(), 120000000LL);
    const QDBusObjectPath trackId = metadata.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>();
    QVERIFY(!trackId.path().isEmpty());

    QSignalSpy playPauseSpy(&service, &MprisService::playPauseRequested);
    QSignalSpy nextSpy(&service, &MprisService::nextRequested);
    QSignalSpy seekSpy(&service, &MprisService::seekRequested);
    QSignalSpy setPosSpy(&service, &MprisService::setPositionRequested);
    QSignalSpy volumeSpy(&service, &MprisService::volumeChangeRequested);
    QSignalSpy rateSpy(&service, &MprisService::rateChangeRequested);
    QSignalSpy fullscreenSpy(&service, &MprisService::fullscreenChangeRequested);

    const auto callOk = [](const QDBusMessage &reply) {
        return reply.type() != QDBusMessage::ErrorMessage;
    };
    QVERIFY(callOk(player.call(QStringLiteral("PlayPause"))));
    QVERIFY(callOk(player.call(QStringLiteral("Next"))));
    QVERIFY(callOk(player.call(QStringLiteral("Seek"), 5000000LL)));
    QVERIFY(callOk(player.call(QStringLiteral("SetPosition"), trackId, 20000000LL)));
    QCOMPARE(player.setProperty("Volume", 0.4), true);
    QCOMPARE(player.setProperty("Rate", 1.5), true);
    QCOMPARE(root.setProperty("Fullscreen", true), true);

    QTRY_COMPARE(playPauseSpy.count(), 1);
    QTRY_COMPARE(nextSpy.count(), 1);
    QTRY_COMPARE(seekSpy.count(), 1);
    QCOMPARE(seekSpy.takeFirst().at(0).toLongLong(), 5000000LL);
    QTRY_COMPARE(setPosSpy.count(), 1);
    QCOMPARE(setPosSpy.takeFirst().at(0).toLongLong(), 20000000LL);
    QTRY_COMPARE(volumeSpy.count(), 1);
    QVERIFY(qAbs(volumeSpy.takeFirst().at(0).toDouble() - 0.4) < 1e-6);
    QTRY_COMPARE(rateSpy.count(), 1);
    QTRY_COMPARE(fullscreenSpy.count(), 1);
}

QTEST_MAIN(MprisServiceTest)
#include "mprisservice_test.moc"
