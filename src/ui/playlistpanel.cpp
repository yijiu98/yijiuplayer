#include "playlistpanel.h"
#include "icons.h"
#include "playlistitemdelegate.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStandardItem>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

PlaylistPanel::PlaylistPanel(QWidget *parent)
    : QDockWidget(tr("播放列表"), parent)
{
    setObjectName(QStringLiteral("playlistDock"));
    setFeatures(QDockWidget::DockWidgetClosable);
    buildContent();

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, [this] {
        if (m_locked || !m_autoHideAllowed)
            return;
        const QPoint globalPos = QCursor::pos();
        if (rect().contains(mapFromGlobal(globalPos)))
            return;  // 鼠标仍在列表内容、标题栏或其按钮上，不收起
        setPanelVisible(false);
    });

    connect(m_model, &QStandardItemModel::dataChanged, this, &PlaylistPanel::itemsEdited);
    connect(m_model, &QStandardItemModel::rowsInserted, this, &PlaylistPanel::itemsEdited);
    connect(m_model, &QStandardItemModel::rowsRemoved, this, &PlaylistPanel::itemsEdited);
    connect(m_model, &QStandardItemModel::rowsMoved, this, &PlaylistPanel::itemsEdited);
}

void PlaylistPanel::buildContent()
{
    m_model = new PlaylistModel(this);

    m_tabs = new QTabBar;
    m_tabs->setDocumentMode(true);
    m_tabs->setExpanding(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *newButton = new QToolButton;
    newButton->setObjectName(QStringLiteral("playlistNewButton"));
    newButton->setIcon(Icons::icon(Icons::Name::Add));
    newButton->setIconSize({14, 14});
    newButton->setFixedSize(24, 24);
    newButton->setToolTip(tr("新建播放列表"));

    auto *moreButton = new QToolButton;
    moreButton->setObjectName(QStringLiteral("playlistMoreButton"));
    moreButton->setIcon(Icons::icon(Icons::Name::More));
    moreButton->setIconSize({14, 14});
    moreButton->setFixedSize(24, 24);
    moreButton->setPopupMode(QToolButton::InstantPopup);  // 单击立即弹出管理菜单
    moreButton->setToolTip(tr("管理当前列表"));
    auto *listMenu = new QMenu(moreButton);
    listMenu->addAction(tr("重命名当前列表"), this, &PlaylistPanel::renamePlaylistRequested);
    listMenu->addAction(tr("删除当前列表"), this, &PlaylistPanel::deletePlaylistRequested);
    moreButton->setMenu(listMenu);

    auto *tabBarContainer = new QWidget;
    tabBarContainer->setObjectName(QStringLiteral("playlistTabBar"));
    auto *tabLayout = new QHBoxLayout(tabBarContainer);
    tabLayout->setContentsMargins(0, 0, 0, 2);
    tabLayout->setSpacing(2);
    tabLayout->addWidget(m_tabs, 1);
    tabLayout->addWidget(newButton);
    tabLayout->addWidget(moreButton);

    m_backButton = new QToolButton;
    m_backButton->setIcon(Icons::icon(Icons::Name::Back));
    m_backButton->setText(tr("返回上级"));
    m_backButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_backButton->setToolTip(tr("返回上一级目录 (Backspace)"));
    m_backButton->hide();

    m_folderLabel = new QLabel;
    m_folderLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    m_folderLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_folderLabel->hide();

    auto *navLayout = new QHBoxLayout;
    navLayout->setContentsMargins(2, 0, 2, 0);
    navLayout->setSpacing(6);
    navLayout->addWidget(m_backButton);
    navLayout->addWidget(m_folderLabel, 1);

    m_view = new QTreeView;
    m_view->setModel(m_model);
    m_view->setItemDelegate(new PlaylistItemDelegate(m_view));
    m_view->setHeaderHidden(true);
    m_view->setExpandsOnDoubleClick(false);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setMinimumWidth(280);
    m_view->setMouseTracking(true);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->viewport()->setMouseTracking(true);

    m_content = new QWidget;
    m_content->setMouseTracking(true);
    auto *layout = new QVBoxLayout(m_content);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    layout->addWidget(tabBarContainer);
    layout->addLayout(navLayout);
    layout->addWidget(m_view, 1);
    setWidget(m_content);

    // 自定义标题栏：标题 + 锁定 + 关闭
    m_titleBar = new QWidget(this);
    m_titleBar->setFixedHeight(28);
    m_titleBar->setMouseTracking(true);
    auto *titleLayout = new QHBoxLayout(m_titleBar);
    titleLayout->setContentsMargins(10, 2, 4, 2);
    titleLayout->setSpacing(2);
    auto *titleLabel = new QLabel(tr("播放列表"), m_titleBar);
    titleLayout->addWidget(titleLabel);
    titleLayout->addStretch(1);

    m_lockButton = new QToolButton(m_titleBar);
    m_lockButton->setFixedSize(24, 22);
    m_lockButton->setIconSize({14, 14});
    m_lockButton->setIcon(Icons::icon(Icons::Name::Lock));
    m_lockButton->setToolTip(tr("已锁定，点击切换为自动隐藏"));
    titleLayout->addWidget(m_lockButton);

    auto *closeButton = new QToolButton(m_titleBar);
    closeButton->setIcon(Icons::icon(Icons::Name::Close));
    closeButton->setIconSize({13, 13});
    closeButton->setFixedSize(24, 22);
    closeButton->setToolTip(tr("关闭播放列表"));
    titleLayout->addWidget(closeButton);
    setTitleBarWidget(m_titleBar);

    connect(closeButton, &QToolButton::clicked, this, [this] { setPanelVisible(false, false); });
    connect(m_tabs, &QTabBar::currentChanged, this, &PlaylistPanel::playlistSelected);
    connect(newButton, &QToolButton::clicked, this, &PlaylistPanel::newPlaylistRequested);
    connect(m_lockButton, &QToolButton::clicked, this, [this] { setLocked(!m_locked); });
    connect(m_backButton, &QToolButton::clicked, this, [this] {
        if (goBack())
            m_view->setFocus();
    });
    connect(m_view, &QTreeView::activated, this, &PlaylistPanel::itemActivated);
    connect(m_view, &QTreeView::customContextMenuRequested, this, &PlaylistPanel::showContextMenu);

    installEventFilter(this);
    m_content->installEventFilter(this);
    m_titleBar->installEventFilter(this);
    m_view->installEventFilter(this);
}

void PlaylistPanel::setDocuments(const QVector<PlaylistDocument> &documents, int currentIndex)
{
    QSignalBlocker blocker(m_tabs);
    while (m_tabs->count() > 0)
        m_tabs->removeTab(0);
    for (const PlaylistDocument &doc : documents) {
        const int tab = m_tabs->addTab(doc.name);
        m_tabs->setTabToolTip(tab, doc.name);
    }
    m_tabs->setCurrentIndex(currentIndex);
}

void PlaylistPanel::setLocked(bool locked)
{
    const bool changed = (m_locked != locked);
    m_locked = locked;
    m_hideTimer->stop();
    m_lockButton->setIcon(Icons::icon(locked ? Icons::Name::Lock : Icons::Name::Unlock));
    m_lockButton->setToolTip(locked ? tr("已锁定，点击切换为自动隐藏")
                                    : tr("自动隐藏，点击锁定播放列表"));
    if (!m_autoHideAllowed) {
        setPanelVisible(false, false);
    } else if (locked) {
        setPanelVisible(true, isVisible() && window()->isVisible());
    } else if (!window()->isVisible()) {
        setPanelVisible(false, false);
    }
    if (changed)
        emit lockChanged(locked);
}

void PlaylistPanel::setAutoHideAllowed(bool allowed)
{
    m_autoHideAllowed = allowed;
    m_hideTimer->stop();
    setPanelVisible(allowed && m_locked, false);
}

bool PlaylistPanel::isPanelVisible() const
{
    return m_targetVisible && isVisible();
}

void PlaylistPanel::resetSizeConstraints()
{
    setMinimumWidth(0);
    setMaximumWidth(QWIDGETSIZE_MAX);
}

void PlaylistPanel::setPanelVisible(bool visible, bool animate)
{
    if (!visible && !m_animation && isVisible() && width() > 0)
        m_savedWidth = width();

    const bool currentlyVisible = isVisible();
    if (visible == m_targetVisible && !m_animation && visible == currentlyVisible)
        return;

    m_targetVisible = visible;
    if (m_animation) {
        delete m_animation;
        m_animation = nullptr;
    }

    if (!visible && !currentlyVisible) {
        resetSizeConstraints();
        return;
    }

    const int startWidth = currentlyVisible ? qMax(0, width()) : 0;
    const int endWidth = visible ? qMax(280, m_savedWidth) : 0;
    if (!animate || !window()->isVisible() || startWidth == endWidth) {
        resetSizeConstraints();
        if (visible) {
            show();
            if (width() > 0)
                m_savedWidth = width();
        } else {
            hide();
        }
        return;
    }

    setFixedWidth(startWidth);
    if (visible)
        show();

    auto *animation = new QVariantAnimation(this);
    m_animation = animation;
    animation->setStartValue(startWidth);
    animation->setEndValue(endWidth);
    animation->setDuration(visible ? 190 : 160);
    animation->setEasingCurve(visible ? QEasingCurve::OutCubic : QEasingCurve::InCubic);
    connect(animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        setFixedWidth(value.toInt());
    });
    connect(animation, &QVariantAnimation::finished, this, [this, animation] {
        if (m_animation != animation)
            return;
        m_animation = nullptr;
        animation->deleteLater();
        if (m_targetVisible) {
            resetSizeConstraints();
            show();
            if (width() > 0)
                m_savedWidth = width();
        } else {
            hide();
            resetSizeConstraints();
        }
    });
    animation->start();
}

void PlaylistPanel::updateHover(const QPoint &globalPos)
{
    if (m_locked || !m_autoHideAllowed)
        return;

    QWidget *w = window();
    const QRect windowRect(w->mapToGlobal(QPoint(0, 0)), w->size());
    const bool inWindow = windowRect.contains(globalPos);
    const bool inDock = isVisible() && rect().contains(mapFromGlobal(globalPos));
    const bool nearRightEdge = inWindow && globalPos.x() >= windowRect.right() - 32;

    if (inDock || nearRightEdge) {
        m_hideTimer->stop();
        setPanelVisible(true);
    } else if (isVisible()) {
        scheduleHide();
    }
}

void PlaylistPanel::scheduleHide()
{
    if (!m_locked && m_autoHideAllowed && isVisible() && !m_hideTimer->isActive())
        m_hideTimer->start(250);
}

void PlaylistPanel::clearSelection()
{
    m_view->clearSelection();
    m_view->setCurrentIndex(QModelIndex());
}

void PlaylistPanel::selectItem(QStandardItem *item)
{
    if (!item)
        return;
    const QModelIndex idx = m_model->indexFromItem(item);
    m_view->setCurrentIndex(idx);
    m_view->scrollTo(idx);
}

void PlaylistPanel::refreshNavigation()
{
    const bool canBack = m_model->canGoBack();
    m_backButton->setVisible(canBack);
    m_folderLabel->setVisible(canBack);
    if (canBack) {
        const QString folder = m_model->currentFolderPath();
        m_folderLabel->setText(QDir::toNativeSeparators(folder));
        m_folderLabel->setToolTip(folder);
    }
}

bool PlaylistPanel::goBack()
{
    if (!m_model->goBack())
        return false;
    refreshNavigation();
    emit navigatedBack();
    return true;
}

void PlaylistPanel::removeSelectedItems()
{
    const auto selected = m_view->selectionModel()->selectedRows();
    QSet<int> sourceIndices;
    for (const QModelIndex &index : selected)
        sourceIndices.insert(m_model->sourceIndexForIndex(index));
    sourceIndices.remove(-1);
    if (sourceIndices.isEmpty())
        return;

    const auto ret = QMessageBox::question(
        this, tr("移除播放列表条目"),
        tr("确定移除选中的 %1 项吗？此操作不会删除磁盘文件。").arg(sourceIndices.size()));
    if (ret != QMessageBox::Yes)
        return;

    QVector<int> indices = sourceIndices.values();
    std::sort(indices.begin(), indices.end(), std::greater<int>());
    for (int sourceIndex : indices)
        m_model->removeItemAt(sourceIndex);
    m_view->clearSelection();
    emit itemsEdited();
}

void PlaylistPanel::moveSelectedItem(int delta)
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid())
        return;
    QStandardItem *item = m_model->itemFromIndex(current);
    const int newRow = m_model->moveItem(item, delta);
    if (newRow >= 0) {
        selectItem(m_model->item(newRow));
        emit itemsEdited();
    }
}

void PlaylistPanel::showContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_view->indexAt(pos);
    if (!index.isValid())
        return;
    if (!m_view->selectionModel()->isSelected(index)) {
        m_view->selectionModel()->select(
            index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    m_view->setCurrentIndex(index);

    QMenu menu;
    if (m_model->isFile(index))
        menu.addAction(tr("播放"), this, [this, index] { emit itemActivated(index); });
    if (m_model->isFolder(index))
        menu.addAction(tr("进入文件夹"), this, [this, index] { emit itemActivated(index); });
    menu.addAction(tr("上移 (PageUp)"), this, [this] { moveSelectedItem(-1); });
    menu.addAction(tr("下移 (PageDown)"), this, [this] { moveSelectedItem(1); });
    menu.addSeparator();
    menu.addAction(tr("删除 (Delete)"), this, &PlaylistPanel::removeSelectedItems);
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

bool PlaylistPanel::eventFilter(QObject *watched, QEvent *event)
{
    const bool onPanel = watched == this || watched == m_content || watched == m_titleBar;
    if (onPanel || watched == m_view) {
        if (event->type() == QEvent::Enter && onPanel)
            m_hideTimer->stop();
        if (event->type() == QEvent::MouseMove)
            updateHover(QCursor::pos());
        if (event->type() == QEvent::Leave && onPanel)
            scheduleHide();
    }

    if (watched == m_view && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key()) {
        case Qt::Key_Space:
            emit togglePauseRequested();
            return true;
        case Qt::Key_C:
            emit speedStepRequested(1);
            return true;
        case Qt::Key_X:
            emit speedStepRequested(-1);
            return true;
        case Qt::Key_Z:
            emit speedResetRequested();
            return true;
        case Qt::Key_Delete:
            removeSelectedItems();
            return true;
        case Qt::Key_PageUp:
            moveSelectedItem(-1);
            return true;
        case Qt::Key_PageDown:
            moveSelectedItem(1);
            return true;
        case Qt::Key_Backspace:
            goBack();
            return true;
        default:
            break;
        }
    }
    return QDockWidget::eventFilter(watched, event);
}
