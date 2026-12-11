#include "mprisservice.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDebug>

#include <cmath>

class MprisRootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool Fullscreen READ fullscreen WRITE setFullscreen)
    Q_PROPERTY(bool CanSetFullscreen READ canSetFullscreen CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRootAdaptor(MprisService *service)
        : QDBusAbstractAdaptor(service)
        , m_service(service)
    {
    }

    bool canQuit() const { return true; }
    bool fullscreen() const { return m_service->m_fullscreen; }
    void setFullscreen(bool on) { emit m_service->fullscreenChangeRequested(on); }
    bool canSetFullscreen() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("YijiuPlayer"); }
    QString desktopEntry() const { return QStringLiteral("yijiuplayer"); }
    QStringList supportedUriSchemes() const { return {QStringLiteral("file")}; }
    QStringList supportedMimeTypes() const
    {
        return {
            QStringLiteral("video/mp4"), QStringLiteral("video/x-matroska"),
            QStringLiteral("video/webm"), QStringLiteral("video/x-msvideo"),
            QStringLiteral("video/mpeg"), QStringLiteral("video/quicktime"),
            QStringLiteral("audio/mpeg"), QStringLiteral("audio/flac"),
            QStringLiteral("audio/ogg"), QStringLiteral("audio/mp4")
        };
    }

public slots:
    void Raise() { emit m_service->raiseRequested(); }
    void Quit() { emit m_service->quitRequested(); }

private:
    MprisService *m_service;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay CONSTANT)
    Q_PROPERTY(bool CanPause READ canPause CONSTANT)
    Q_PROPERTY(bool CanSeek READ canSeek CONSTANT)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)

public:
    explicit MprisPlayerAdaptor(MprisService *service)
        : QDBusAbstractAdaptor(service)
        , m_service(service)
    {
    }

    QString playbackStatus() const { return m_service->m_playbackStatus; }
    double rate() const { return m_service->m_rate; }
    void setRate(double value) { emit m_service->rateChangeRequested(value); }
    double minimumRate() const { return 0.1; }
    double maximumRate() const { return 10.0; }
    QVariantMap metadata() const { return m_service->m_metadata; }
    double volume() const { return m_service->m_volume; }
    void setVolume(double value) { emit m_service->volumeChangeRequested(value); }
    qlonglong position() const { return m_service->m_positionUs; }
    bool canGoNext() const { return m_service->m_canGoNext; }
    bool canGoPrevious() const { return m_service->m_canGoPrevious; }
    bool canPlay() const { return true; }
    bool canPause() const { return true; }
    bool canSeek() const { return true; }
    bool canControl() const { return true; }

public slots:
    void Next() { emit m_service->nextRequested(); }
    void Previous() { emit m_service->previousRequested(); }
    void Pause() { emit m_service->pauseRequested(); }
    void PlayPause() { emit m_service->playPauseRequested(); }
    void Stop() { emit m_service->stopRequested(); }
    void Play() { emit m_service->playRequested(); }
    void Seek(qlonglong offsetUs) { emit m_service->seekRequested(offsetUs); }
    void SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs)
    {
        if (m_service->matchesTrack(trackId) && positionUs >= 0)
            emit m_service->setPositionRequested(positionUs);
    }
    void OpenUri(const QString &uri) { emit m_service->openUriRequested(uri); }

signals:
    void Seeked(qlonglong Position);

private:
    MprisService *m_service;
};

MprisService::MprisService(QObject *parent)
    : QObject(parent)
{
    auto *bus = new QDBusConnection(QDBusConnection::sessionBus());
    if (!bus->isConnected()) {
        qInfo("MprisService: no session bus, MPRIS disabled");
        delete bus;
        return;
    }

    new MprisRootAdaptor(this);
    m_playerAdaptor = new MprisPlayerAdaptor(this);

    // 多开时若默认总线名已被占用，按 MPRIS 约定追加实例后缀
    m_serviceName = QStringLiteral("org.mpris.MediaPlayer2.yijiuplayer");
    if (!bus->registerService(m_serviceName)) {
        m_serviceName += QStringLiteral(".instance%1").arg(QCoreApplication::applicationPid());
        if (!bus->registerService(m_serviceName)) {
            qWarning() << "MprisService: failed to register" << m_serviceName
                       << bus->lastError().message();
            delete bus;
            return;
        }
    }

    if (!bus->registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), this,
                             QDBusConnection::ExportAdaptors)) {
        qWarning() << "MprisService: failed to register object" << bus->lastError().message();
        bus->unregisterService(m_serviceName);
        delete bus;
        return;
    }

    m_registered = true;
}

MprisService::~MprisService()
{
    if (m_registered) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
        bus.unregisterService(m_serviceName);
    }
}

bool MprisService::matchesTrack(const QDBusObjectPath &trackId) const
{
    const auto current = m_metadata.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>();
    return !current.path().isEmpty() && current.path() == trackId.path();
}

void MprisService::emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changed)
{
    if (!m_registered || changed.isEmpty())
        return;
    QDBusMessage message = QDBusMessage::createSignal(
        QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    message << interfaceName << changed << QStringList();
    QDBusConnection::sessionBus().send(message);
}

void MprisService::setPlaybackStatus(const QString &status)
{
    if (m_playbackStatus == status)
        return;
    m_playbackStatus = status;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("PlaybackStatus"), status}});
}

void MprisService::setMetadata(const QString &title, const QString &url)
{
    ++m_trackCounter;
    m_metadata = {
        {QStringLiteral("mpris:trackid"),
         QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/track/%1").arg(m_trackCounter))},
        {QStringLiteral("xesam:title"), title},
        {QStringLiteral("xesam:url"), url}
    };
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Metadata"), m_metadata}});
}

void MprisService::setDuration(qint64 durationUs)
{
    if (m_metadata.isEmpty() || durationUs <= 0)
        return;
    m_metadata[QStringLiteral("mpris:length")] = durationUs;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Metadata"), m_metadata}});
}

void MprisService::clearMetadata()
{
    m_positionUs = 0;
    m_metadata.clear();
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Metadata"), m_metadata},
                           {QStringLiteral("Position"), m_positionUs}});
}

void MprisService::setPosition(qint64 positionUs)
{
    m_positionUs = qMax<qint64>(0, positionUs);
}

void MprisService::notifySeeked(qint64 positionUs)
{
    setPosition(positionUs);
    if (!m_registered)
        return;
    emit m_playerAdaptor->Seeked(m_positionUs);
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Position"), m_positionUs}});
}

void MprisService::setVolume(double volume)
{
    const double clamped = qBound(0.0, volume, 1.0);
    if (qAbs(m_volume - clamped) < 1e-4)
        return;
    m_volume = clamped;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Volume"), m_volume}});
}

void MprisService::setRate(double rate)
{
    if (qAbs(m_rate - rate) < 1e-4)
        return;
    m_rate = rate;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Rate"), m_rate}});
}

void MprisService::setFullscreen(bool fullscreen)
{
    if (m_fullscreen == fullscreen)
        return;
    m_fullscreen = fullscreen;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2"),
                          {{QStringLiteral("Fullscreen"), m_fullscreen}});
}

void MprisService::setCanGoNext(bool can)
{
    if (m_canGoNext == can)
        return;
    m_canGoNext = can;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("CanGoNext"), m_canGoNext}});
}

void MprisService::setCanGoPrevious(bool can)
{
    if (m_canGoPrevious == can)
        return;
    m_canGoPrevious = can;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("CanGoPrevious"), m_canGoPrevious}});
}

#include "mprisservice.moc"
