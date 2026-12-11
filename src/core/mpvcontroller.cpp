#include "mpvcontroller.h"

#include <mpv/client.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

MpvController::MpvController(QObject *parent)
    : QObject(parent)
    , m_mpv(mpv_create())
{
    if (!m_mpv)
        qFatal("MpvController: mpv_create() failed");

    // 内嵌播放：不接终端、不读用户 mpv 配置，日志只留错误级别。
    // vo=libmpv 是关键：让 mpv 走 render API 呈现到我们的 OpenGL 控件，
    // 否则 mpv 会自建原生窗口，Qt 侧的画面更新会被饿死。
    mpv_set_option_string(m_mpv, "terminal", "no");
    mpv_set_option_string(m_mpv, "msg-level", "all=error");
    mpv_set_option_string(m_mpv, "vo", "libmpv");
    mpv_set_option_string(m_mpv, "config", "no");
    // 进度由应用层统一持久化到 yijiuplayer.json，禁止 libmpv 在 ~/.cache/mpv 写磁盘缓存或记忆文件
    mpv_set_option_string(m_mpv, "cache-on-disk", "no");
    mpv_set_option_string(m_mpv, "save-position-on-quit", "no");
    mpv_set_option_string(m_mpv, "resume-playback", "no");
    mpv_set_option_string(m_mpv, "hwdec", "auto-safe");
    mpv_set_option_string(m_mpv, "slang", "chi,chs,cht,eng");
    mpv_set_option_string(m_mpv, "alang", "chi,eng,jpn");

    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "mute", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "track-list/count", MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 0, "aid", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 0, "sid", MPV_FORMAT_STRING);

    mpv_set_wakeup_callback(m_mpv, &MpvController::wakeupCallback, this);

    if (mpv_initialize(m_mpv) < 0)
        qFatal("MpvController: mpv_initialize() failed");
}

MpvController::~MpvController()
{
    if (m_mpv)
        mpv_terminate_destroy(m_mpv);
}

void MpvController::openFile(const QString &path)
{
    const QByteArray file = path.toUtf8();
    const char *cmd[] = {"loadfile", file.constData(), "replace", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvController::stop()
{
    const char *cmd[] = {"stop", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvController::setPaused(bool paused)
{
    int flag = paused ? 1 : 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvController::seek(double seconds, bool absolute)
{
    const QByteArray target = QByteArray::number(seconds, 'f', 3);
    const char *flag = absolute ? "absolute+exact" : "relative+exact";
    const char *cmd[] = {"seek", target.constData(), flag, nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvController::setSpeed(double speed)
{
    mpv_set_property(m_mpv, "speed", MPV_FORMAT_DOUBLE, &speed);
}

void MpvController::setVolume(int volume)
{
    double v = volume;
    mpv_set_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &v);
}

void MpvController::setMute(bool muted)
{
    int flag = muted ? 1 : 0;
    mpv_set_property(m_mpv, "mute", MPV_FORMAT_FLAG, &flag);
}

QVector<MediaTrack> MpvController::tracks(const QString &type) const
{
    QVector<MediaTrack> result;
    if (!m_mpv)
        return result;
    char *json = nullptr;
    if (mpv_get_property(m_mpv, "track-list", MPV_FORMAT_STRING, &json) < 0 || !json)
        return result;
    const QJsonArray array = QJsonDocument::fromJson(QByteArray(json)).array();
    mpv_free(json);

    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("type")).toString() != type)
            continue;
        MediaTrack track;
        track.id = object.value(QStringLiteral("id")).toInt(-1);
        track.type = type;
        track.title = object.value(QStringLiteral("title")).toString();
        track.language = object.value(QStringLiteral("lang")).toString();
        track.codec = object.value(QStringLiteral("codec")).toString();
        track.selected = object.value(QStringLiteral("selected")).toBool(false);
        if (track.id >= 0)
            result.append(track);
    }
    return result;
}

int MpvController::selectedTrackId(const QString &type) const
{
    const auto available = tracks(type);
    for (const MediaTrack &track : available) {
        if (track.selected)
            return track.id;
    }
    return -1;
}

bool MpvController::selectTrack(const QString &type, int id)
{
    if (type != QLatin1String("audio") && type != QLatin1String("sub"))
        return false;
    const QByteArray property = type == QLatin1String("audio") ? "aid" : "sid";
    const QByteArray value = id < 0 ? "no" : QByteArray::number(id);
    return mpv_set_property_string(m_mpv, property.constData(), value.constData()) >= 0;
}

void MpvController::wakeupCallback(void *ctx)
{
    QMetaObject::invokeMethod(static_cast<MpvController *>(ctx),
                              "processMpvEvents",
                              Qt::QueuedConnection);
}

void MpvController::processMpvEvents()
{
    if (!m_mpv)
        return;
    while (mpv_event *event = mpv_wait_event(m_mpv, 0)) {
        if (event->event_id == MPV_EVENT_NONE)
            break;
        handleEvent(event);
    }
}

void MpvController::handleEvent(mpv_event *event)
{
    switch (event->event_id) {
    case MPV_EVENT_PROPERTY_CHANGE: {
        auto *prop = static_cast<mpv_event_property *>(event->data);
        if (!prop->data)
            return;
        if (qstrcmp(prop->name, "time-pos") == 0 && prop->format == MPV_FORMAT_DOUBLE) {
            emit positionChanged(*static_cast<double *>(prop->data));
        }
        else if (qstrcmp(prop->name, "duration") == 0 && prop->format == MPV_FORMAT_DOUBLE)
            emit durationChanged(*static_cast<double *>(prop->data));
        else if (qstrcmp(prop->name, "pause") == 0 && prop->format == MPV_FORMAT_FLAG)
            emit pauseChanged(*static_cast<int *>(prop->data) != 0);
        else if (qstrcmp(prop->name, "volume") == 0 && prop->format == MPV_FORMAT_DOUBLE)
            emit volumeChanged(qRound(*static_cast<double *>(prop->data)));
        else if (qstrcmp(prop->name, "mute") == 0 && prop->format == MPV_FORMAT_FLAG)
            emit muteChanged(*static_cast<int *>(prop->data) != 0);
        else if (qstrcmp(prop->name, "track-list/count") == 0 && prop->format == MPV_FORMAT_INT64)
            emit tracksChanged();
        else if ((qstrcmp(prop->name, "aid") == 0 || qstrcmp(prop->name, "sid") == 0)
                 && prop->format == MPV_FORMAT_STRING)
            emit tracksChanged();
        break;
    }
    case MPV_EVENT_FILE_LOADED:
        emit fileLoaded();
        break;
    case MPV_EVENT_END_FILE: {
        auto *end = static_cast<mpv_event_end_file *>(event->data);
        if (end->reason == MPV_END_FILE_REASON_EOF)
            emit playbackFinished();
        else if (end->reason == MPV_END_FILE_REASON_ERROR)
            emit fileError(QString::fromUtf8(mpv_error_string(end->error)));
        break;
    }
    default:
        break;
    }
}
