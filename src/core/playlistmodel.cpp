#include "playlistmodel.h"
#include "ui/icons.h"

#include <QApplication>
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QPalette>
#include <QSet>
#include <QStyle>

#include <algorithm>
#include <cmath>

QString PlaylistModel::formatFileSize(qint64 bytes)
{
    if (bytes < 0)
        return {};
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    double value = double(bytes);
    const char *units[] = {"KiB", "MiB", "GiB", "TiB"};
    for (const char *unit : units) {
        value /= 1024.0;
        if (value < 1024.0 || qstrcmp(unit, "TiB") == 0)
            return QStringLiteral("%1 %2").arg(value, 0, 'f', 1).arg(unit);
    }
    return {};
}

QString PlaylistModel::formatDuration(double seconds)
{
    if (seconds <= 0 || std::isnan(seconds))
        return {};
    const int total = int(seconds + 0.5);
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h)
               .arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

static void sortNatural(QList<QFileInfo> &entries)
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(entries.begin(), entries.end(), [&collator](const QFileInfo &a, const QFileInfo &b) {
        return collator.compare(a.fileName(), b.fileName()) < 0;
    });
}

PlaylistModel::PlaylistModel(QObject *parent)
    : QStandardItemModel(parent)
{
}

void PlaylistModel::setItems(const QJsonArray &items)
{
    m_rootItems = items;
    m_folderPath.clear();
    rebuildView();
}

QJsonArray PlaylistModel::currentItems() const
{
    QJsonArray items = m_rootItems;
    for (int folderIndex : m_folderPath) {
        if (folderIndex < 0 || folderIndex >= items.size())
            return {};
        const QJsonObject folder = items.at(folderIndex).toObject();
        if (folder.value(QStringLiteral("kind")).toString() != QLatin1String("folder"))
            return {};
        items = folder.value(QStringLiteral("children")).toArray();
    }
    return items;
}

QJsonObject PlaylistModel::currentFolderObject() const
{
    QJsonObject folder;
    QJsonArray items = m_rootItems;
    for (int folderIndex : m_folderPath) {
        if (folderIndex < 0 || folderIndex >= items.size())
            return {};
        folder = items.at(folderIndex).toObject();
        if (folder.value(QStringLiteral("kind")).toString() != QLatin1String("folder"))
            return {};
        items = folder.value(QStringLiteral("children")).toArray();
    }
    return folder;
}

QJsonArray PlaylistModel::replaceAtPath(const QJsonArray &root, QVector<int> path,
                                        const QJsonArray &replacement)
{
    if (path.isEmpty())
        return replacement;

    const int folderIndex = path.first();
    path.removeFirst();
    if (folderIndex < 0 || folderIndex >= root.size())
        return root;

    QJsonArray updated = root;
    QJsonObject folder = updated.at(folderIndex).toObject();
    folder[QStringLiteral("children")] = replaceAtPath(
        folder.value(QStringLiteral("children")).toArray(), path, replacement);
    updated[folderIndex] = folder;
    return updated;
}

QJsonArray PlaylistModel::markFolderScannedAtPath(const QJsonArray &root, QVector<int> path,
                                                  const QJsonArray &children)
{
    if (path.isEmpty())
        return root;
    const int folderIndex = path.first();
    path.removeFirst();
    if (folderIndex < 0 || folderIndex >= root.size())
        return root;

    QJsonArray updated = root;
    QJsonObject folder = updated.at(folderIndex).toObject();
    if (path.isEmpty()) {
        folder[QStringLiteral("children")] = children;
        folder[QStringLiteral("lazy")] = false;
    } else {
        folder[QStringLiteral("children")] = markFolderScannedAtPath(
            folder.value(QStringLiteral("children")).toArray(), path, children);
    }
    updated[folderIndex] = folder;
    return updated;
}

void PlaylistModel::replaceCurrentItems(const QJsonArray &replacement)
{
    m_rootItems = replaceAtPath(m_rootItems, m_folderPath, replacement);
}

QString PlaylistModel::currentFolderPath() const
{
    return currentFolderObject().value(QStringLiteral("path")).toString();
}

bool PlaylistModel::currentFolderNeedsScan() const
{
    return currentFolderObject().value(QStringLiteral("lazy")).toBool(false);
}

void PlaylistModel::setCurrentFolderItems(const QJsonArray &items)
{
    m_rootItems = markFolderScannedAtPath(m_rootItems, m_folderPath, items);
    rebuildView();
}

bool PlaylistModel::enterFolder(const QModelIndex &index)
{
    if (!isFolder(index))
        return false;
    const int sourceIndex = sourceIndexForIndex(index);
    if (sourceIndex < 0)
        return false;
    m_folderPath.append(sourceIndex);
    rebuildView();
    return true;
}

bool PlaylistModel::goBack()
{
    if (m_folderPath.isEmpty())
        return false;
    m_folderPath.removeLast();
    rebuildView();
    return true;
}

bool PlaylistModel::isFile(const QModelIndex &index) const
{
    return index.isValid() && index.data(KindRole).toInt() == int(NodeKind::File);
}

bool PlaylistModel::isFolder(const QModelIndex &index) const
{
    return index.isValid() && index.data(KindRole).toInt() == int(NodeKind::Folder);
}

QString PlaylistModel::pathForIndex(const QModelIndex &index) const
{
    return index.isValid() ? index.data(PathRole).toString() : QString();
}

int PlaylistModel::sourceIndexForIndex(const QModelIndex &index) const
{
    return index.isValid() ? index.data(SourceIndexRole).toInt() : -1;
}

QStandardItem *PlaylistModel::createViewItem(const QJsonObject &object, int sourceIndex)
{
    const bool folder = object.value(QStringLiteral("kind")).toString()
                        == QLatin1String("folder");
    const QString path = object.value(QStringLiteral("path")).toString();
    QString name = object.value(QStringLiteral("name")).toString();
    if (name.isEmpty())
        name = folder ? tr("文件夹") : QFileInfo(path).completeBaseName();

    qint64 size = -1;
    if (!folder) {
        if (object.contains(QStringLiteral("size")))
            size = object.value(QStringLiteral("size")).toVariant().toLongLong();
        else if (!path.isEmpty())
            size = QFileInfo(path).size();
    }

    auto *item = new QStandardItem(name);
    item->setData(int(folder ? NodeKind::Folder : NodeKind::File), KindRole);
    item->setData(path, PathRole);
    item->setData(sourceIndex, SourceIndexRole);
    item->setData(size, FileSizeRole);
    item->setData(object.value(QStringLiteral("duration")).toDouble(-1.0), DurationRole);
    item->setToolTip(object.value(QStringLiteral("lazy")).toBool(false)
                         ? tr("%1\n进入后扫描目录").arg(path)
                         : (path.isEmpty() ? name : path));
    item->setEditable(false);
    return item;
}

void PlaylistModel::rebuildView()
{
    clear();
    const QJsonArray items = currentItems();
    for (int i = 0; i < items.size(); ++i)
        invisibleRootItem()->appendRow(createViewItem(items.at(i).toObject(), i));
}

void PlaylistModel::addFile(const QString &path)
{
    if (path.isEmpty())
        return;
    QJsonObject object;
    object[QStringLiteral("kind")] = QStringLiteral("file");
    object[QStringLiteral("name")] = QFileInfo(path).completeBaseName();
    object[QStringLiteral("path")] = path;
    object[QStringLiteral("size")] = double(QFileInfo(path).size());
    QJsonArray items = currentItems();
    items.append(object);
    replaceCurrentItems(items);
    invisibleRootItem()->appendRow(createViewItem(object, items.size() - 1));
}

int PlaylistModel::addItems(const QJsonArray &itemsToAdd)
{
    if (itemsToAdd.isEmpty())
        return 0;
    QJsonArray items = currentItems();
    int added = 0;
    for (const QJsonValue &value : itemsToAdd) {
        if (!value.isObject())
            continue;
        items.append(value);
        invisibleRootItem()->appendRow(createViewItem(value.toObject(), items.size() - 1));
        ++added;
    }
    if (added > 0)
        replaceCurrentItems(items);
    return added;
}

bool PlaylistModel::removeItem(QStandardItem *item)
{
    return item && removeItemAt(item->index().data(SourceIndexRole).toInt());
}

bool PlaylistModel::removeItemAt(int sourceIndex)
{
    QJsonArray items = currentItems();
    if (sourceIndex < 0 || sourceIndex >= items.size())
        return false;
    items.removeAt(sourceIndex);
    replaceCurrentItems(items);
    invisibleRootItem()->removeRow(sourceIndex);
    for (int i = sourceIndex; i < invisibleRootItem()->rowCount(); ++i)
        invisibleRootItem()->child(i)->setData(i, SourceIndexRole);
    return true;
}

int PlaylistModel::moveItem(QStandardItem *item, int delta)
{
    if (!item)
        return -1;
    const int row = item->index().data(SourceIndexRole).toInt();
    const int target = row + delta;
    QJsonArray items = currentItems();
    if (row < 0 || row >= items.size() || target < 0 || target >= items.size())
        return -1;

    const QJsonValue value = items.at(row);
    items[row] = items.at(target);
    items[target] = value;
    replaceCurrentItems(items);
    const auto taken = invisibleRootItem()->takeRow(row);
    invisibleRootItem()->insertRow(target, taken);
    invisibleRootItem()->child(row)->setData(row, SourceIndexRole);
    invisibleRootItem()->child(target)->setData(target, SourceIndexRole);
    return target;
}

QVector<QStandardItem *> PlaylistModel::fileItems() const
{
    QVector<QStandardItem *> result;
    const int count = invisibleRootItem()->rowCount();
    for (int i = 0; i < count; ++i) {
        QStandardItem *item = invisibleRootItem()->child(i);
        if (item->data(KindRole).toInt() == int(NodeKind::File))
            result.append(item);
    }
    return result;
}

int PlaylistModel::playableCount() const
{
    return fileItems().size();
}

QStandardItem *PlaylistModel::fileItemAt(int flatIndex) const
{
    if (flatIndex < 0)
        return nullptr;
    const auto files = fileItems();
    return flatIndex < files.size() ? files.at(flatIndex) : nullptr;
}

int PlaylistModel::flatIndexOf(const QModelIndex &index) const
{
    if (!isFile(index))
        return -1;
    QStandardItem *target = itemFromIndex(index);
    return fileItems().indexOf(target);
}

int PlaylistModel::firstFlatIndexOfPath(const QString &path) const
{
    const auto files = fileItems();
    for (int i = 0; i < files.size(); ++i) {
        if (files.at(i)->data(PathRole).toString() == path)
            return i;
    }
    return -1;
}

void PlaylistModel::collectFilePaths(const QJsonArray &items, QStringList &out)
{
    for (const QJsonValue &value : items) {
        const QJsonObject object = value.toObject();
        const QString kind = object.value(QStringLiteral("kind")).toString();
        const QString path = object.value(QStringLiteral("path")).toString();
        if (kind == QLatin1String("folder")) {
            collectFilePaths(object.value(QStringLiteral("children")).toArray(), out);
        } else if (kind == QLatin1String("file") && !path.isEmpty()) {
            out.append(path);
        }
    }
}

QStringList PlaylistModel::allFilePaths() const
{
    QStringList result;
    collectFilePaths(m_rootItems, result);
    return result;
}

void PlaylistModel::setCurrentPath(const QString &path)
{
    if (m_currentPath == path)
        return;
    m_currentPath = path;
    refreshAppearance();
}

void PlaylistModel::refreshAppearance()
{
    if (invisibleRootItem()->rowCount() > 0) {
        emit dataChanged(index(0, 0), index(invisibleRootItem()->rowCount() - 1, 0),
                         {Qt::DisplayRole, Qt::DecorationRole, Qt::BackgroundRole,
                          Qt::FontRole, CurrentRole, SubtitleRole});
    }
}

void PlaylistModel::notifyHistory(const QString &path)
{
    if (path.isEmpty())
        return;
    const int count = invisibleRootItem()->rowCount();
    for (int i = 0; i < count; ++i)
        notifyPathRecursive(invisibleRootItem()->child(i), path);
}

void PlaylistModel::notifyPathRecursive(QStandardItem *item, const QString &path)
{
    if (!item)
        return;
    if (item->data(KindRole).toInt() == int(NodeKind::File)
        && item->data(PathRole).toString() == path) {
        emit dataChanged(indexFromItem(item), indexFromItem(item),
                         {Qt::DisplayRole, Qt::ToolTipRole, SubtitleRole, ProgressRole});
    }
}

bool PlaylistModel::isSupportedMediaPath(const QString &path)
{
    static const QSet<QString> kExtensions = {
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"),
        QStringLiteral("avi"), QStringLiteral("mov"), QStringLiteral("flv"),
        QStringLiteral("wmv"), QStringLiteral("m4v"), QStringLiteral("ts"),
        QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("3gp"),
        QStringLiteral("rm"), QStringLiteral("rmvb"), QStringLiteral("ogv"),
        QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("aac"),
        QStringLiteral("ogg"), QStringLiteral("wav"), QStringLiteral("m4a"),
        QStringLiteral("wma"), QStringLiteral("opus")
    };
    return kExtensions.contains(QFileInfo(path).suffix().toLower());
}

QJsonArray PlaylistModel::scanDirectoryToJson(const QString &dirPath, bool recursive)
{
    const QFileInfo info(dirPath);
    if (!info.exists() || !info.isDir())
        return {};
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QJsonArray() : scanDirectoryItems(canonical, recursive);
}

QJsonArray PlaylistModel::scanDirectoryItems(const QString &dirPath, bool recursive)
{
    QDir dir(dirPath);
    QJsonArray result;
    QList<QFileInfo> files = dir.entryInfoList(
        QDir::Files | QDir::Readable | QDir::NoDotAndDotDot, QDir::NoSort);
    sortNatural(files);
    for (const QFileInfo &file : files) {
        if (!isSupportedMediaPath(file.filePath()))
            continue;
        const QString canonical = file.canonicalFilePath();
        if (canonical.isEmpty())
            continue;
        QJsonObject object;
        object[QStringLiteral("kind")] = QStringLiteral("file");
        object[QStringLiteral("name")] = file.completeBaseName();
        object[QStringLiteral("path")] = canonical;
        object[QStringLiteral("size")] = double(file.size());
        result.append(object);
    }

    QList<QFileInfo> dirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::NoSort);
    sortNatural(dirs);
    for (const QFileInfo &sub : dirs) {
        if (sub.isSymLink())  // 避免符号链接造成目录循环
            continue;
        const QString canonical = sub.canonicalFilePath();
        if (canonical.isEmpty())
            continue;
        QJsonObject object;
        object[QStringLiteral("kind")] = QStringLiteral("folder");
        object[QStringLiteral("name")] = sub.fileName();
        object[QStringLiteral("path")] = canonical;
        if (recursive) {
            const QJsonArray children = scanDirectoryItems(canonical, true);
            if (children.isEmpty())
                continue;
            object[QStringLiteral("children")] = children;
        } else {
            object[QStringLiteral("lazy")] = true;
        }
        result.append(object);
    }
    return result;
}

QVariant PlaylistModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QStandardItemModel::data(index, role);

    const int kind = QStandardItemModel::data(index, KindRole).toInt();
    const QString path = QStandardItemModel::data(index, PathRole).toString();
    const bool isCurrent = !path.isEmpty() && path == m_currentPath;
    const bool isPlayingItem = isCurrent && kind == int(NodeKind::File);

    if (role == CurrentRole)
        return isPlayingItem;

    if (kind == int(NodeKind::Folder)) {
        if (role == Qt::DecorationRole)
            return Icons::icon(Icons::Name::Folder, QColor(96, 165, 250));
        return QStandardItemModel::data(index, role);
    }

    if (kind == int(NodeKind::File)) {
        const auto historyIt = m_history ? m_history->constFind(path)
                                         : PlaybackHistoryMap::const_iterator();
        const bool hasHistory = m_history && historyIt != m_history->constEnd();
        double duration = QStandardItemModel::data(index, DurationRole).toDouble();
        if (duration <= 0 && hasHistory)
            duration = historyIt->duration;
        const qint64 size = QStandardItemModel::data(index, FileSizeRole).toLongLong();

        int percent = -1;
        if (hasHistory && historyIt->duration > 0 && historyIt->lastPosition > 1.0) {
            percent = qBound(1, qRound(historyIt->lastPosition / historyIt->duration * 100.0), 99);
        }

        QStringList meta;
        if (size >= 0)
            meta << formatFileSize(size);
        if (duration > 0)
            meta << formatDuration(duration);
        if (percent > 0)
            meta << tr("看到 %1%").arg(percent);

        if (role == Qt::DisplayRole)
            return QStandardItemModel::data(index, role).toString();
        if (role == SubtitleRole)
            return meta.join(QStringLiteral(" · "));
        if (role == ProgressRole)
            return percent;
        if (role == Qt::DecorationRole) {
            if (isPlayingItem)
                return Icons::icon(Icons::Name::Play, QColor(59, 130, 246));
            return Icons::icon(Icons::Name::Video,
                               QApplication::palette().color(QPalette::PlaceholderText));
        }
        if (role == Qt::ToolTipRole) {
            QString tip = QStandardItemModel::data(index, role).toString();
            if (!meta.isEmpty())
                tip += QLatin1Char('\n') + meta.join(QStringLiteral(" · "));
            return tip;
        }
        if (isPlayingItem) {
            if (role == Qt::BackgroundRole)
                return QColor(59, 130, 246, 28);
            if (role == Qt::FontRole) {
                QFont font = QStandardItemModel::data(index, role).value<QFont>();
                font.setBold(true);
                return font;
            }
        }
    }
    return QStandardItemModel::data(index, role);
}
