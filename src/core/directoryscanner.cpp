#include "directoryscanner.h"

#include "playlistmodel.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QThread>

#include <algorithm>

class ScanWorker : public QObject
{
    Q_OBJECT
public:
    ScanWorker(const QString &rootPath, bool recursive,
               const std::shared_ptr<std::atomic_bool> &cancelRequested)
        : m_rootPath(rootPath)
        , m_recursive(recursive)
        , m_cancelRequested(cancelRequested)
    {
    }

public slots:
    void run()
    {
        int directories = 0;
        int files = 0;
        QJsonArray items;
        const bool cancelled = scan(m_rootPath, m_recursive, items, directories, files);
        emit finished(items, files, cancelled);
    }

signals:
    void progress(int directories, int files, const QString &currentPath);
    void finished(const QJsonArray &items, int fileCount, bool cancelled);

private:
    static void sortNatural(QList<QFileInfo> &entries)
    {
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(entries.begin(), entries.end(), [&collator](const QFileInfo &a, const QFileInfo &b) {
            return collator.compare(a.fileName(), b.fileName()) < 0;
        });
    }

    bool isCancelled() const { return m_cancelRequested->load(); }

    bool scan(const QString &dirPath, bool recursive, QJsonArray &out,
              int &directories, int &files)
    {
        if (isCancelled())
            return true;

        QDir dir(dirPath);
        if (!dir.exists())
            return false;

        QList<QFileInfo> fileEntries = dir.entryInfoList(
            QDir::Files | QDir::Readable | QDir::NoDotAndDotDot, QDir::NoSort);
        sortNatural(fileEntries);
        for (const QFileInfo &file : fileEntries) {
            if (isCancelled())
                return true;
            if (!PlaylistModel::isSupportedMediaPath(file.filePath()))
                continue;
            const QString canonical = file.canonicalFilePath();
            if (canonical.isEmpty())
                continue;
            QJsonObject object;
            object[QStringLiteral("kind")] = QStringLiteral("file");
            object[QStringLiteral("name")] = file.completeBaseName();
            object[QStringLiteral("path")] = canonical;
            object[QStringLiteral("size")] = double(file.size());
            out.append(object);
            ++files;
            if (files % 50 == 0)
                emit progress(directories, files, dirPath);
        }

        QList<QFileInfo> dirEntries = dir.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::NoSort);
        sortNatural(dirEntries);
        for (const QFileInfo &sub : dirEntries) {
            if (isCancelled())
                return true;
            if (sub.isSymLink())  // 避免符号链接造成目录循环
                continue;
            const QString canonical = sub.canonicalFilePath();
            if (canonical.isEmpty())
                continue;
            ++directories;
            emit progress(directories, files, canonical);

            QJsonObject object;
            object[QStringLiteral("kind")] = QStringLiteral("folder");
            object[QStringLiteral("name")] = sub.fileName();
            object[QStringLiteral("path")] = canonical;
            if (recursive) {
                QJsonArray children;
                if (scan(canonical, true, children, directories, files))
                    return true;
                if (children.isEmpty())
                    continue;
                object[QStringLiteral("children")] = children;
            } else {
                object[QStringLiteral("lazy")] = true;
            }
            out.append(object);
        }
        return false;
    }

    QString m_rootPath;
    bool m_recursive = false;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
};

DirectoryScanner::DirectoryScanner(QObject *parent)
    : QObject(parent)
{
}

DirectoryScanner::~DirectoryScanner()
{
    cancel();
    if (m_thread)
        m_thread->wait();
}

bool DirectoryScanner::start(const QString &dirPath, bool recursive)
{
    if (m_running)
        return false;
    const QFileInfo info(dirPath);
    if (!info.exists() || !info.isDir())
        return false;

    m_running = true;
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    auto *worker = new ScanWorker(info.canonicalFilePath(), recursive, m_cancelRequested);
    auto *thread = new QThread;
    m_thread = thread;
    worker->moveToThread(thread);

    connect(thread, &QThread::started, worker, &ScanWorker::run);
    connect(worker, &ScanWorker::progress, this, &DirectoryScanner::progress,
            Qt::QueuedConnection);
    connect(worker, &ScanWorker::finished, this,
            [this](const QJsonArray &items, int fileCount, bool cancelled) {
        m_running = false;
        emit finished(items, fileCount, cancelled);
    }, Qt::QueuedConnection);
    connect(worker, &ScanWorker::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, thread] {
        if (m_thread == thread) {
            m_thread = nullptr;
            m_cancelRequested.reset();
        }
    });
    thread->start();
    return true;
}

void DirectoryScanner::cancel()
{
    if (m_cancelRequested)
        m_cancelRequested->store(true);
}

bool DirectoryScanner::isRunning() const
{
    return m_running;
}

#include "directoryscanner.moc"
