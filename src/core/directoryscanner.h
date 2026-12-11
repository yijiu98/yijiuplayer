#ifndef DIRECTORYSCANNER_H
#define DIRECTORYSCANNER_H

#include <QJsonArray>
#include <QObject>
#include <QString>

#include <atomic>
#include <memory>

class QThread;

// 在独立线程中扫描目录。recursive=false 时只扫描当前层，子目录以 lazy 节点返回，
// 用户进入该子目录后再启动新的扫描。
class DirectoryScanner : public QObject
{
    Q_OBJECT
public:
    explicit DirectoryScanner(QObject *parent = nullptr);
    ~DirectoryScanner() override;

    bool start(const QString &dirPath, bool recursive);
    void cancel();
    bool isRunning() const;

signals:
    void progress(int directories, int files, const QString &currentPath);
    void finished(const QJsonArray &items, int fileCount, bool cancelled);

private:
    QThread *m_thread = nullptr;
    bool m_running = false;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
};

#endif // DIRECTORYSCANNER_H
