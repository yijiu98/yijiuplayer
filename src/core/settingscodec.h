#ifndef SETTINGSCODEC_H
#define SETTINGSCODEC_H

#include "playlistdocument.h"
#include "playlistmodel.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QVector>

// 配置格式编解码，独立出来便于覆盖多列表格式和 0.1 单列表迁移测试。
class SettingsCodec
{
public:
    struct DecodedPlaylists
    {
        QVector<PlaylistDocument> documents;
        PlaybackHistoryMap history;
    };

    static DecodedPlaylists decodePlaylists(const QJsonObject &root,
                                            const QString &defaultListName);
    static QJsonArray historyToJson(const PlaybackHistoryMap &history);
    static PlaybackHistoryMap historyFromJson(const QJsonArray &array);

    // 收集所有列表树中引用到的文件路径（含未展开的懒加载子目录）
    static QSet<QString> referencedPaths(const QVector<PlaylistDocument> &documents);

    // 启动时自动清理历史记录：
    // 1. 移除未被任何列表引用、磁盘已不存在且超过 staleDays 天未播放的记录；
    // 2. 总数超过 maxEntries 时按最近播放时间保留前 maxEntries 条。
    // 返回清理掉的条数。
    static int pruneHistory(PlaybackHistoryMap &history,
                            const QSet<QString> &referenced,
                            int maxEntries = 2000,
                            int staleDays = 90,
                            const QDateTime &now = QDateTime::currentDateTime());
};

#endif // SETTINGSCODEC_H
