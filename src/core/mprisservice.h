#ifndef MPRISERVICE_H
#define MPRISERVICE_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class MprisRootAdaptor;
class MprisPlayerAdaptor;
class QDBusObjectPath;

// 将播放器状态暴露到会话总线的 org.mpris.MediaPlayer2，
// 供桌面环境的多媒体键、顶栏/锁屏媒体卡片控制。
// 没有可用会话总线时自动退化为未注册状态，不影响本地播放。
class MprisService : public QObject
{
    Q_OBJECT
public:
    explicit MprisService(QObject *parent = nullptr);
    ~MprisService() override;

    bool isRegistered() const { return m_registered; }
    QString serviceName() const { return m_serviceName; }

    void setPlaybackStatus(const QString &status);
    void setMetadata(const QString &title, const QString &url);
    void setDuration(qint64 durationUs);
    void clearMetadata();
    void setPosition(qint64 positionUs);
    void notifySeeked(qint64 positionUs);
    void setVolume(double volume);
    void setRate(double rate);
    void setFullscreen(bool fullscreen);
    void setCanGoNext(bool can);
    void setCanGoPrevious(bool can);

signals:
    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(qint64 offsetUs);
    void setPositionRequested(qint64 positionUs);
    void openUriRequested(const QString &uri);
    void raiseRequested();
    void quitRequested();
    void volumeChangeRequested(double volume);
    void rateChangeRequested(double rate);
    void fullscreenChangeRequested(bool fullscreen);

private:
    friend class MprisRootAdaptor;
    friend class MprisPlayerAdaptor;

    void emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changed);
    bool matchesTrack(const QDBusObjectPath &trackId) const;

    bool m_registered = false;
    QString m_serviceName;
    MprisPlayerAdaptor *m_playerAdaptor = nullptr;
    QString m_playbackStatus = QStringLiteral("Stopped");
    QVariantMap m_metadata;
    qint64 m_positionUs = 0;
    double m_volume = 1.0;
    double m_rate = 1.0;
    bool m_fullscreen = false;
    bool m_canGoNext = false;
    bool m_canGoPrevious = false;
    quint64 m_trackCounter = 0;
};

#endif // MPRISERVICE_H
