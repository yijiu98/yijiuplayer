#ifndef PLAYLISTPANEL_H
#define PLAYLISTPANEL_H

#include <QDockWidget>

#include "core/playlistdocument.h"
#include "core/playlistmodel.h"

class QTabBar;
class QTreeView;
class QToolButton;
class QPushButton;
class QLabel;
class QTimer;
class QVariantAnimation;

// 右侧播放列表 Dock：
// 内聚列表标签页、新建/管理入口、锁定/边缘悬停自动隐藏、展开收起动画、
// 目录返回导航和双行卡片列表视图，通过信号与 MainWindow 协作。
class PlaylistPanel : public QDockWidget
{
    Q_OBJECT
public:
    explicit PlaylistPanel(QWidget *parent = nullptr);

    PlaylistModel *model() const { return m_model; }
    bool isLocked() const { return m_locked; }

    void setDocuments(const QVector<PlaylistDocument> &documents, int currentIndex);
    void setLocked(bool locked);
    void setAutoHideAllowed(bool allowed);  // 全屏/迷你模式下禁用边缘唤出
    void setPanelVisible(bool visible, bool animate = true);
    bool isPanelVisible() const;

    void clearSelection();
    void selectItem(QStandardItem *item);
    void refreshNavigation();
    bool goBack();
    void updateHover(const QPoint &globalPos);  // 主窗口中央区域鼠标移动时联动边缘唤出

public slots:
    void removeSelectedItems();
    void moveSelectedItem(int delta);

signals:
    void itemActivated(const QModelIndex &index);
    void navigatedBack();
    void newPlaylistRequested();
    void renamePlaylistRequested();
    void deletePlaylistRequested();
    void playlistSelected(int index);
    void itemsEdited();
    void lockChanged(bool locked);
    void togglePauseRequested();
    void speedStepRequested(int delta);
    void speedResetRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildContent();
    void resetSizeConstraints();
    void scheduleHide();
    void showContextMenu(const QPoint &pos);

    PlaylistModel *m_model = nullptr;
    QTabBar *m_tabs = nullptr;
    QTreeView *m_view = nullptr;
    QToolButton *m_lockButton = nullptr;
    QToolButton *m_backButton = nullptr;
    QLabel *m_folderLabel = nullptr;
    QWidget *m_titleBar = nullptr;
    QWidget *m_content = nullptr;

    QTimer *m_hideTimer = nullptr;
    QVariantAnimation *m_animation = nullptr;
    int m_savedWidth = 320;
    bool m_targetVisible = true;
    bool m_locked = true;
    bool m_autoHideAllowed = true;
};

#endif // PLAYLISTPANEL_H
