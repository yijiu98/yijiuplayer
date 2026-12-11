#ifndef PLAYLISTMODEL_H
#define PLAYLISTMODEL_H

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardItemModel>
#include <QString>
#include <QVector>

struct PlaybackHistory
{
    double lastPosition = 0.0;
    double duration = 0.0;
    QDateTime lastPlayed;
};

using PlaybackHistoryMap = QHash<QString, PlaybackHistory>;

// 数据层保存完整列表树；视图层只展示当前目录下的文件和子文件夹。
// 目录导航通过 m_folderPath 进入/后退，双击文件夹不会像树一样只展开节点。
class PlaylistModel : public QStandardItemModel
{
    Q_OBJECT
public:
    enum Roles {
        KindRole = Qt::UserRole + 1,
        PathRole,
        SourceIndexRole,
        FileSizeRole,
        DurationRole,
        CurrentRole,     // 是否为当前播放项
        ProgressRole,    // 续播进度百分比（0~99，无进度为 -1）
        SubtitleRole     // 列表第二行展示的元信息（大小 · 时长 · 看到 N%）
    };

    enum class NodeKind { File = 0, Folder = 1 };

    explicit PlaylistModel(QObject *parent = nullptr);

    void setHistoryStore(const PlaybackHistoryMap *store) { m_history = store; }
    void notifyHistory(const QString &path);
    void setCurrentPath(const QString &path);
    void refreshAppearance();  // 主题切换时刷新依赖调色板的装饰图标

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void setItems(const QJsonArray &items);
    QJsonArray rootItems() const { return m_rootItems; }

    bool canGoBack() const { return !m_folderPath.isEmpty(); }
    bool enterFolder(const QModelIndex &index);
    bool goBack();
    QString currentFolderPath() const;
    bool currentFolderNeedsScan() const;
    void setCurrentFolderItems(const QJsonArray &items);

    bool isFile(const QModelIndex &index) const;
    bool isFolder(const QModelIndex &index) const;
    QString pathForIndex(const QModelIndex &index) const;
    int sourceIndexForIndex(const QModelIndex &index) const;

    void addFile(const QString &path);
    int addItems(const QJsonArray &items);
    bool removeItem(QStandardItem *item);
    bool removeItemAt(int sourceIndex);
    int moveItem(QStandardItem *item, int delta);  // 返回移动后的视图行号，失败 -1

    QVector<QStandardItem *> fileItems() const;
    int playableCount() const;
    QStandardItem *fileItemAt(int flatIndex) const;
    int flatIndexOf(const QModelIndex &index) const;
    int firstFlatIndexOfPath(const QString &path) const;
    QStringList allFilePaths() const;

    static bool isSupportedMediaPath(const QString &path);
    static QJsonArray scanDirectoryToJson(const QString &dirPath, bool recursive);
    static QString formatFileSize(qint64 bytes);
    static QString formatDuration(double seconds);

private:
    QJsonArray currentItems() const;
    void replaceCurrentItems(const QJsonArray &replacement);
    static QJsonArray replaceAtPath(const QJsonArray &root, QVector<int> path,
                                    const QJsonArray &replacement);
    static QJsonArray markFolderScannedAtPath(const QJsonArray &root, QVector<int> path,
                                              const QJsonArray &children);
    QJsonObject currentFolderObject() const;
    QStandardItem *createViewItem(const QJsonObject &object, int sourceIndex);
    void rebuildView();
    void notifyPathRecursive(QStandardItem *item, const QString &path);
    static QJsonArray scanDirectoryItems(const QString &dirPath, bool recursive);
    static void collectFilePaths(const QJsonArray &items, QStringList &out);

    QJsonArray m_rootItems;
    QVector<int> m_folderPath;
    const PlaybackHistoryMap *m_history = nullptr;
    QString m_currentPath;
};

#endif // PLAYLISTMODEL_H
