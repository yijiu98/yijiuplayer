#include "settingscodec.h"

#include <QDateTime>
#include <QFileInfo>
#include <algorithm>
#include <functional>

SettingsCodec::DecodedPlaylists SettingsCodec::decodePlaylists(
    const QJsonObject &root, const QString &defaultListName)
{
    DecodedPlaylists result;
    result.history = historyFromJson(root.value(QStringLiteral("history")).toArray());

    const QJsonArray playlists = root.value(QStringLiteral("playlists")).toArray();
    for (const QJsonValue &value : playlists) {
        const QJsonObject object = value.toObject();
        PlaylistDocument doc;
        doc.name = object.value(QStringLiteral("name")).toString();
        if (doc.name.isEmpty())
            doc.name = defaultListName;
        doc.items = object.value(QStringLiteral("items")).toArray();
        result.documents.append(doc);
    }

    // 兼容 0.1 的单列表 + 条目内嵌进度格式。
    if (result.documents.isEmpty() && root.contains(QStringLiteral("playlist"))) {
        PlaylistDocument doc;
        doc.name = defaultListName;
        const QJsonArray oldEntries = root.value(QStringLiteral("playlist")).toArray();
        for (const QJsonValue &value : oldEntries) {
            const QJsonObject entry = value.toObject();
            const QString path = entry.value(QStringLiteral("path")).toString();
            if (path.isEmpty())
                continue;

            QJsonObject node;
            node[QStringLiteral("kind")] = QStringLiteral("file");
            node[QStringLiteral("name")] = entry.value(QStringLiteral("title")).toString();
            node[QStringLiteral("path")] = path;
            doc.items.append(node);

            PlaybackHistory history;
            history.lastPosition = entry.value(QStringLiteral("lastPosition")).toDouble();
            history.duration = entry.value(QStringLiteral("duration")).toDouble();
            history.lastPlayed = QDateTime::fromString(
                entry.value(QStringLiteral("lastPlayed")).toString(), Qt::ISODate);
            result.history.insert(path, history);
        }
        result.documents.append(doc);
    }
    return result;
}

QJsonArray SettingsCodec::historyToJson(const PlaybackHistoryMap &history)
{
    QJsonArray array;
    QStringList paths = history.keys();
    std::sort(paths.begin(), paths.end());
    for (const QString &path : paths) {
        const PlaybackHistory &record = history[path];
        QJsonObject object;
        object[QStringLiteral("path")] = path;
        object[QStringLiteral("lastPosition")] = record.lastPosition;
        object[QStringLiteral("duration")] = record.duration;
        object[QStringLiteral("lastPlayed")] = record.lastPlayed.toString(Qt::ISODate);
        array.append(object);
    }
    return array;
}

PlaybackHistoryMap SettingsCodec::historyFromJson(const QJsonArray &array)
{
    PlaybackHistoryMap history;
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        const QString path = object.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            continue;
        PlaybackHistory record;
        record.lastPosition = object.value(QStringLiteral("lastPosition")).toDouble();
        record.duration = object.value(QStringLiteral("duration")).toDouble();
        record.lastPlayed = QDateTime::fromString(
            object.value(QStringLiteral("lastPlayed")).toString(), Qt::ISODate);
        history.insert(path, record);
    }
    return history;
}

QSet<QString> SettingsCodec::referencedPaths(const QVector<PlaylistDocument> &documents)
{
    QSet<QString> paths;
    const std::function<void(const QJsonArray &)> collect = [&](const QJsonArray &items) {
        for (const QJsonValue &value : items) {
            const QJsonObject object = value.toObject();
            const QString path = object.value(QStringLiteral("path")).toString();
            if (!path.isEmpty())
                paths.insert(path);
            collect(object.value(QStringLiteral("children")).toArray());
        }
    };
    for (const PlaylistDocument &doc : documents)
        collect(doc.items);
    return paths;
}

int SettingsCodec::pruneHistory(PlaybackHistoryMap &history,
                                const QSet<QString> &referenced,
                                int maxEntries,
                                int staleDays,
                                const QDateTime &now)
{
    int removed = 0;
    const QDateTime cutoff = now.addDays(-staleDays);
    for (auto it = history.begin(); it != history.end();) {
        const QString &path = it.key();
        const QDateTime lastPlayed = it.value().lastPlayed;
        const bool expired = !lastPlayed.isValid() || lastPlayed < cutoff;
        if (!referenced.contains(path) && !QFileInfo::exists(path) && expired) {
            it = history.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }

    if (maxEntries >= 0 && history.size() > maxEntries) {
        QStringList sortedPaths = history.keys();
        std::sort(sortedPaths.begin(), sortedPaths.end(),
                  [&history](const QString &a, const QString &b) {
                      const QDateTime ta = history.value(a).lastPlayed;
                      const QDateTime tb = history.value(b).lastPlayed;
                      if (ta != tb)
                          return ta > tb;  // 最近播放的优先保留
                      return a < b;
                  });
        for (int i = maxEntries; i < sortedPaths.size(); ++i) {
            history.remove(sortedPaths.at(i));
            ++removed;
        }
    }
    return removed;
}
