#include <QTemporaryDir>
#include <QTest>

#include "core/settingscodec.h"

class SettingsCodecTest : public QObject
{
    Q_OBJECT
private slots:
    void decodesCurrentFormat();
    void migratesLegacySingleList();
    void historyRoundTrip();
    void prunesStaleAndOverflowHistory();
};

void SettingsCodecTest::decodesCurrentFormat()
{
    QJsonObject first;
    first["name"] = "默认列表";
    first["items"] = QJsonArray{QJsonObject{{"kind", "file"}, {"path", "/a.mp4"}}};
    QJsonObject second;
    second["name"] = "动画";
    second["items"] = QJsonArray{};
    QJsonObject root;
    root["playlists"] = QJsonArray{first, second};
    root["history"] = QJsonArray{QJsonObject{
        {"path", "/a.mp4"}, {"lastPosition", 18.5}, {"duration", 60.0}}};

    const auto decoded = SettingsCodec::decodePlaylists(root, "默认");
    QCOMPARE(decoded.documents.size(), 2);
    QCOMPARE(decoded.documents.at(0).name, QString("默认列表"));
    QCOMPARE(decoded.documents.at(1).name, QString("动画"));
    QCOMPARE(decoded.history.value("/a.mp4").lastPosition, 18.5);
}

void SettingsCodecTest::migratesLegacySingleList()
{
    QJsonObject legacyEntry;
    legacyEntry["path"] = "/old.mp4";
    legacyEntry["title"] = "旧视频";
    legacyEntry["lastPosition"] = 18.5;
    legacyEntry["duration"] = 90.0;
    legacyEntry["lastPlayed"] = "2026-12-10T10:00:00";
    QJsonObject root;
    root["playlist"] = QJsonArray{legacyEntry};

    const auto decoded = SettingsCodec::decodePlaylists(root, "默认列表");
    QCOMPARE(decoded.documents.size(), 1);
    QCOMPARE(decoded.documents.at(0).items.size(), 1);
    const QJsonObject node = decoded.documents.at(0).items.at(0).toObject();
    QCOMPARE(node.value("kind").toString(), QString("file"));
    QCOMPARE(node.value("name").toString(), QString("旧视频"));
    QCOMPARE(decoded.history.value("/old.mp4").duration, 90.0);
    QVERIFY(decoded.history.value("/old.mp4").lastPlayed.isValid());
}

void SettingsCodecTest::historyRoundTrip()
{
    PlaybackHistoryMap history;
    history["/a.mp4"].lastPosition = 25.0;
    history["/a.mp4"].duration = 60.0;
    history["/a.mp4"].lastPlayed = QDateTime(QDate(2026, 12, 10), QTime(10, 0, 0));
    const PlaybackHistoryMap decoded = SettingsCodec::historyFromJson(
        SettingsCodec::historyToJson(history));
    QCOMPARE(decoded.value("/a.mp4").lastPosition, 25.0);
    QCOMPARE(decoded.value("/a.mp4").duration, 60.0);
    QCOMPARE(decoded.value("/a.mp4").lastPlayed, history.value("/a.mp4").lastPlayed);
}

void SettingsCodecTest::prunesStaleAndOverflowHistory()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString existingFile = temp.path() + "/still-on-disk.mp4";
    {
        QFile f(existingFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }

    const QDateTime now(QDate(2026, 12, 11), QTime(12, 0, 0));
    PlaybackHistoryMap history;
    // 1. 已删除、未引用、超过 90 天未播 -> 应清理
    history["/gone-old.mp4"] = {10.0, 100.0, now.addDays(-120)};
    // 2. 已删除但仍在播放列表中（如未挂载的移动硬盘） -> 保留
    history["/usb-unplugged.mp4"] = {20.0, 100.0, now.addDays(-200)};
    // 3. 已删除但最近刚播过 -> 保留
    history["/gone-recent.mp4"] = {30.0, 100.0, now.addDays(-5)};
    // 4. 磁盘仍存在且最近播过 -> 保留
    history[existingFile] = {40.0, 100.0, now.addDays(-10)};

    // 嵌套懒加载目录中的引用也应被收集
    PlaylistDocument doc;
    doc.name = "列表";
    QJsonObject folder{{"kind", "folder"}, {"name", "sub"},
                       {"children", QJsonArray{QJsonObject{{"kind", "file"},
                                                           {"path", "/usb-unplugged.mp4"}}}}};
    doc.items = QJsonArray{folder};
    const QSet<QString> referenced = SettingsCodec::referencedPaths({doc});
    QVERIFY(referenced.contains("/usb-unplugged.mp4"));

    QCOMPARE(SettingsCodec::pruneHistory(history, referenced, 2000, 90, now), 1);
    QCOMPARE(history.size(), 3);
    QVERIFY(!history.contains("/gone-old.mp4"));
    QVERIFY(history.contains("/usb-unplugged.mp4"));

    // 5. 超过容量上限时按 LRU 淘汰最久未播放的记录（共 5 条，保留最近 3 条，淘汰 2 条）
    history["/recent-1.mp4"] = {1.0, 10.0, now.addDays(-1)};
    history["/recent-2.mp4"] = {2.0, 10.0, now.addDays(-2)};
    const int overflowRemoved = SettingsCodec::pruneHistory(history, referenced, 3, 90, now);
    QCOMPARE(overflowRemoved, 2);
    QCOMPARE(history.size(), 3);
    QVERIFY(!history.contains(existingFile));          // -10 天，倒数第二旧
    QVERIFY(!history.contains("/usb-unplugged.mp4"));  // -200 天，最旧
    QVERIFY(history.contains("/recent-1.mp4"));
    QVERIFY(history.contains("/recent-2.mp4"));
    QVERIFY(history.contains("/gone-recent.mp4"));     // -5 天，第三新
}

QTEST_MAIN(SettingsCodecTest)
#include "settingscodec_test.moc"
