#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "core/directoryscanner.h"
#include "core/playlistmodel.h"

class PlaylistModelTest : public QObject
{
    Q_OBJECT
private slots:
    void naturalSortAndLazyFolders();
    void incrementalOperationsAndCurrentHighlight();
    void backgroundScanner();
};

static bool writeFile(const QString &path, const QByteArray &contents = "video")
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

void PlaylistModelTest::naturalSortAndLazyFolders()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString root = temp.path();
    QVERIFY(writeFile(root + "/video10.mp4"));
    QVERIFY(writeFile(root + "/video2.mp4"));
    QVERIFY(writeFile(root + "/video1.mp4"));
    QVERIFY(writeFile(root + "/part10/clip.mp4"));
    QVERIFY(writeFile(root + "/part2/clip.mp4"));
    QVERIFY(writeFile(root + "/ignore.txt"));

    const QJsonArray items = PlaylistModel::scanDirectoryToJson(root, false);
    QCOMPARE(items.size(), 5);
    QCOMPARE(items.at(0).toObject().value("name").toString(), QString("video1"));
    QCOMPARE(items.at(1).toObject().value("name").toString(), QString("video2"));
    QCOMPARE(items.at(2).toObject().value("name").toString(), QString("video10"));
    QCOMPARE(items.at(3).toObject().value("name").toString(), QString("part2"));
    QCOMPARE(items.at(4).toObject().value("name").toString(), QString("part10"));
    QVERIFY(items.at(3).toObject().value("lazy").toBool());

    PlaylistModel model;
    model.setItems(items);
    QVERIFY(model.enterFolder(model.index(3, 0)));
    QVERIFY(model.currentFolderNeedsScan());
    QCOMPARE(model.rowCount(), 0);
    model.setCurrentFolderItems(PlaylistModel::scanDirectoryToJson(
        model.currentFolderPath(), false));
    QVERIFY(!model.currentFolderNeedsScan());
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(model.goBack());
}

void PlaylistModelTest::incrementalOperationsAndCurrentHighlight()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString root = temp.path();
    const QString a = root + "/a.mp4";
    const QString b = root + "/b.mp4";
    const QString c = root + "/c.mp4";
    QVERIFY(writeFile(a, "a"));
    QVERIFY(writeFile(b, "bb"));
    QVERIFY(writeFile(c, "ccc"));

    PlaybackHistoryMap history;
    history[a].duration = 125.0;
    history[a].lastPosition = 20.0;

    PlaylistModel model;
    model.setHistoryStore(&history);
    model.setItems(PlaylistModel::scanDirectoryToJson(root, false));
    QCOMPARE(model.rowCount(), 3);

    const QString displayA = model.data(model.index(0, 0), Qt::DisplayRole).toString();
    QCOMPARE(displayA, QString("a"));
    const QString subtitleA = model.data(model.index(0, 0), PlaylistModel::SubtitleRole).toString();
    QVERIFY(subtitleA.contains("2:05"));
    QVERIFY(subtitleA.contains("看到 16%"));
    QVERIFY(subtitleA.contains("B"));
    QCOMPARE(model.data(model.index(0, 0), PlaylistModel::ProgressRole).toInt(), 16);

    model.setCurrentPath(a);
    QVERIFY(model.data(model.index(0, 0), PlaylistModel::CurrentRole).toBool());
    QVERIFY(!model.data(model.index(0, 0), Qt::DecorationRole).value<QIcon>().isNull());
    QVERIFY(model.data(model.index(0, 0), Qt::BackgroundRole).isValid());
    QVERIFY(model.data(model.index(0, 0), Qt::FontRole).value<QFont>().bold());

    model.setCurrentPath(b);
    QVERIFY(!model.data(model.index(0, 0), PlaylistModel::CurrentRole).toBool());
    QVERIFY(!model.data(model.index(0, 0), Qt::BackgroundRole).isValid());
    QVERIFY(model.data(model.index(1, 0), PlaylistModel::CurrentRole).toBool());
    QVERIFY(model.data(model.index(1, 0), Qt::BackgroundRole).isValid());

    QCOMPARE(model.moveItem(model.item(1), -1), 0);
    QCOMPARE(model.item(0)->text(), QString("b"));
    QVERIFY(model.removeItemAt(0));
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.item(0)->data(PlaylistModel::SourceIndexRole).toInt(), 0);
    QCOMPARE(model.allFilePaths().size(), 2);

    model.addFile(a);
    QCOMPARE(model.rowCount(), 3);
}

void PlaylistModelTest::backgroundScanner()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QVERIFY(writeFile(temp.path() + "/root.mp4"));
    QVERIFY(writeFile(temp.path() + "/sub/nested.mkv"));

    DirectoryScanner scanner;
    QSignalSpy finishedSpy(&scanner, &DirectoryScanner::finished);
    QVERIFY(scanner.start(temp.path(), true));
    QTRY_VERIFY_WITH_TIMEOUT(!finishedSpy.isEmpty(), 5000);
    const QList<QVariant> args = finishedSpy.takeFirst();
    const QJsonArray items = args.at(0).value<QJsonArray>();
    QCOMPARE(args.at(1).toInt(), 2);
    QVERIFY(!args.at(2).toBool());
    QCOMPARE(items.size(), 2);

    // finished 发出后应立即可以复用同一 scanner（即使底层线程还在退出）
    QVERIFY(!scanner.isRunning());
    QVERIFY(scanner.start(temp.path(), false));
    QTRY_VERIFY_WITH_TIMEOUT(!finishedSpy.isEmpty(), 5000);
    finishedSpy.clear();

    // 扫描开始前取消
    QVERIFY(scanner.start(temp.path(), true));
    scanner.cancel();
    QTRY_VERIFY_WITH_TIMEOUT(!finishedSpy.isEmpty(), 5000);
    QVERIFY(finishedSpy.takeFirst().at(2).toBool());
}

QTEST_MAIN(PlaylistModelTest)
#include "playlistmodel_test.moc"
