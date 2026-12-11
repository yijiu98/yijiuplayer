#ifndef MPVCONTROLLER_H
#define MPVCONTROLLER_H

#include <QObject>
#include <QString>
#include <QVector>

struct MediaTrack
{
    int id = -1;
    QString type;
    QString title;
    QString language;
    QString codec;
    bool selected = false;
};

struct mpv_handle;
struct mpv_event;

// 对 libmpv 客户端 API 的薄封装。
// 所有 libmpv 调用都在 GUI 线程完成；mpv 的 wakeup 回调把事件
// 派发排队到本对象的 processMpvEvents()。
class MpvController : public QObject
{
    Q_OBJECT
public:
    explicit MpvController(QObject *parent = nullptr);
    ~MpvController() override;

    mpv_handle *handle() const { return m_mpv; }

    void openFile(const QString &path);
    void stop();
    void setPaused(bool paused);
    void seek(double seconds, bool absolute);
    void setSpeed(double speed);
    void setVolume(int volume);
    void setMute(bool muted);

    QVector<MediaTrack> tracks(const QString &type) const;
    int selectedTrackId(const QString &type) const;
    bool selectTrack(const QString &type, int id);  // id < 0 表示关闭该轨道类型

signals:
    void positionChanged(double seconds);
    void durationChanged(double seconds);
    void pauseChanged(bool paused);
    void volumeChanged(int volume);
    void muteChanged(bool muted);
    void fileLoaded();
    void tracksChanged();             // 音视频/字幕轨道列表发生变化
    void playbackFinished();          // 正常播放到文件结尾
    void fileError(const QString &message);

private slots:
    void processMpvEvents();

private:
    static void wakeupCallback(void *ctx);
    void handleEvent(mpv_event *event);

    mpv_handle *m_mpv = nullptr;
};

#endif // MPVCONTROLLER_H
