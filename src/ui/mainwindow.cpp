#include "mainwindow.h"
#include "core/directoryscanner.h"
#include "core/mpvcontroller.h"
#include "core/mpvwidget.h"
#include "core/mprisservice.h"
#include "core/settingscodec.h"
#include "icons.h"
#include "playlistpanel.h"
#include "seekslider.h"
#include "thememanager.h"

#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardItem>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

static const double kResumeMinSeconds = 10.0;
static const double kResumeTailSeconds = 30.0;

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("YijiuPlayer"));
    resize(1150, 700);
    setAcceptDrops(true);

    buildPlaylistPanel();
    buildUi();
    setupMpris();

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    connect(m_saveTimer, &QTimer::timeout, this, &MainWindow::saveSettings);

    m_hideControlsTimer = new QTimer(this);
    m_hideControlsTimer->setSingleShot(true);
    connect(m_hideControlsTimer, &QTimer::timeout, this, [this] {
        m_controls->hide();
        if (!m_cursorBlanked) {
            QApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
            m_cursorBlanked = true;
        }
    });

    m_videoClickTimer = new QTimer(this);
    m_videoClickTimer->setSingleShot(true);
    m_videoClickTimer->setInterval(200);
    connect(m_videoClickTimer, &QTimer::timeout, this, &MainWindow::togglePause);

    m_video->installEventFilter(this);
    m_controls->installEventFilter(this);
    centralWidget()->installEventFilter(this);

    loadSettings();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    m_video = new MpvWidget(this);
    m_controller = m_video->controller();

    // ---- 播放控制条 ----
    m_controls = new QWidget(this);
    m_controls->setObjectName(QStringLiteral("playbackControls"));
    auto *controlsLayout = new QHBoxLayout(m_controls);
    controlsLayout->setContentsMargins(8, 4, 8, 6);
    controlsLayout->setSpacing(4);

    const auto makeBarButton = [this](const QIcon &icon, const QString &tip) {
        auto *button = new QToolButton(m_controls);
        button->setIcon(icon);
        button->setIconSize({18, 18});
        button->setFixedSize(32, 32);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tip);
        return button;
    };

    auto *prevButton = makeBarButton(Icons::icon(Icons::Name::Previous), tr("上一个"));
    m_playButton = makeBarButton(Icons::icon(Icons::Name::Play), tr("播放/暂停 (空格)"));
    m_playButton->setIconSize({20, 20});
    m_playButton->setFixedSize(36, 32);
    auto *nextButton = makeBarButton(Icons::icon(Icons::Name::Next), tr("下一个"));

    m_timeLabel = new QLabel(formatTime(0) + QLatin1String(" / ") + formatTime(0), m_controls);
    QFont timeFont = m_timeLabel->font();
    timeFont.setFeature(QFont::Tag("tnum"), 1);  // 等宽数字，播放时时间标签不左右跳动
    m_timeLabel->setFont(timeFont);
    m_timeLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text); padding: 0 4px;"));

    m_seekSlider = new SeekSlider(m_controls);
    m_seekSlider->setRange(0, 1000);

    m_speedCombo = new QComboBox(m_controls);
    m_speedCombo->setEditable(false);
    for (double s : {0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0})
        m_speedCombo->addItem(QStringLiteral("%1x").arg(s), s);
    m_speedCombo->setCurrentIndex(2);
    m_speedCombo->setToolTip(tr("倍速 (C/X/Z，[ / ])"));
    m_speedCombo->setMinimumWidth(76);

    m_muteButton = makeBarButton(Icons::icon(Icons::Name::Volume), tr("静音 (M)"));

    m_volumeSlider = new QSlider(Qt::Horizontal, m_controls);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(100);
    m_volumeSlider->setFixedWidth(88);
    m_volumeSlider->setToolTip(tr("音量 (↑ / ↓)"));

    m_pinButton = makeBarButton(Icons::icon(Icons::Name::Pin), tr("窗口置顶 (P)"));
    m_pinButton->setCheckable(true);

    m_miniButton = makeBarButton(Icons::icon(Icons::Name::Mini), tr("迷你模式 (Q)"));

    m_fullscreenButton = makeBarButton(Icons::icon(Icons::Name::Fullscreen),
                                       tr("全屏 (F / 双击 / Esc 退出)"));

    controlsLayout->addWidget(prevButton);
    controlsLayout->addWidget(m_playButton);
    controlsLayout->addWidget(nextButton);
    controlsLayout->addWidget(m_timeLabel);
    controlsLayout->addWidget(m_seekSlider, 1);
    controlsLayout->addWidget(m_speedCombo);
    controlsLayout->addWidget(m_muteButton);
    controlsLayout->addWidget(m_volumeSlider);
    controlsLayout->addSpacing(4);
    controlsLayout->addWidget(m_pinButton);
    controlsLayout->addWidget(m_miniButton);
    controlsLayout->addWidget(m_fullscreenButton);

    auto *central = new QWidget(this);
    central->setMouseTracking(true);
    m_video->setMouseTracking(true);
    m_controls->setMouseTracking(true);
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    centralLayout->addWidget(m_video, 1);
    centralLayout->addWidget(m_controls);
    setCentralWidget(central);

    // ---- 菜单 ----
    QMenu *fileMenu = menuBar()->addMenu(tr("文件(&F)"));
    QAction *openAction = fileMenu->addAction(tr("打开文件(&O)..."), this, &MainWindow::openFilesDialog);
    openAction->setShortcut(QKeySequence::Open);
    fileMenu->addAction(tr("打开目录(&D)..."), this, &MainWindow::openDirectoryDialog);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("导入播放列表(&I)..."), this, &MainWindow::importPlaylist);
    fileMenu->addAction(tr("导出当前播放列表(&E)..."), this, &MainWindow::exportPlaylist);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("退出(&Q)"), QKeySequence::Quit, this, &QWidget::close);

    QMenu *playMenu = menuBar()->addMenu(tr("播放(&P)"));
    playMenu->addAction(tr("播放 / 暂停 (Space)"), this, &MainWindow::togglePause);
    playMenu->addAction(tr("上一个"), this, [this] { playNext(-1); });
    playMenu->addAction(tr("下一个"), this, [this] { playNext(1); });
    playMenu->addSeparator();
    playMenu->addAction(tr("快退 5 秒 (←)"), this, [this] { seekBy(-5); });
    playMenu->addAction(tr("快进 5 秒 (→)"), this, [this] { seekBy(5); });
    playMenu->addSeparator();
    playMenu->addAction(tr("加速 0.1 (C)"), this, [this] { stepSpeed(1); });
    playMenu->addAction(tr("减速 0.1 (X)"), this, [this] { stepSpeed(-1); });
    playMenu->addAction(tr("恢复 1.0 倍速 (Z)"), this, [this] { applySpeed(1.0); });
    playMenu->addSeparator();
    playMenu->addAction(tr("降低音量 (↓)"), this, [this] {
        m_volumeSlider->setValue(m_volumeSlider->value() - 5);
    });
    playMenu->addAction(tr("提高音量 (↑)"), this, [this] {
        m_volumeSlider->setValue(m_volumeSlider->value() + 5);
    });
    playMenu->addAction(tr("静音 / 取消静音 (M)"), this, [this] {
        m_controller->setMute(!m_muted);
    });
    playMenu->addAction(tr("全屏切换 (F)"), this, [this] { setFullscreen(!m_fullscreen); });
    playMenu->addSeparator();
    m_audioMenu = playMenu->addMenu(tr("音频轨道"));
    m_subtitleMenu = playMenu->addMenu(tr("字幕轨道"));
    playMenu->addSeparator();

    QMenu *listActions = playMenu->addMenu(tr("列表操作"));
    listActions->addAction(tr("删除选中项 (Delete)"), m_playlistPanel, &PlaylistPanel::removeSelectedItems);
    listActions->addAction(tr("上移选中项 (PageUp)"), m_playlistPanel, [this] {
        m_playlistPanel->moveSelectedItem(-1);
    });
    listActions->addAction(tr("下移选中项 (PageDown)"), m_playlistPanel, [this] {
        m_playlistPanel->moveSelectedItem(1);
    });
    listActions->addAction(tr("返回上一级目录 (Backspace)"), this, [this] {
        if (m_playlistPanel->goBack())
            m_currentFlatIndex = -1;
    });

    QMenu *viewMenu = menuBar()->addMenu(tr("视图(&V)"));
    m_miniAction = viewMenu->addAction(tr("迷你模式 (Q)"), this, [this] {
        setMiniMode(!m_miniMode);
    });
    m_miniAction->setCheckable(true);
    m_pinAction = viewMenu->addAction(tr("窗口置顶 (P)"), this, [this] {
        setAlwaysOnTop(!m_alwaysOnTop);
    });
    m_pinAction->setCheckable(true);
    viewMenu->addSeparator();
    viewMenu->addAction(m_playlistPanel->toggleViewAction());

    QMenu *themeMenu = viewMenu->addMenu(tr("主题"));
    m_themeGroup = new QActionGroup(this);
    m_themeGroup->setExclusive(true);
    const auto addThemeAction = [&](const QString &label, ThemeManager::Mode mode) {
        QAction *action = themeMenu->addAction(label, this, [this, mode] { setTheme(mode); });
        action->setCheckable(true);
        action->setData(int(mode));
        m_themeGroup->addAction(action);
    };
    addThemeAction(tr("跟随系统"), ThemeManager::Mode::System);
    addThemeAction(tr("深色"), ThemeManager::Mode::Dark);
    addThemeAction(tr("浅色"), ThemeManager::Mode::Light);
    const int activeTheme = int(ThemeManager::instance().mode());
    if (QAction *current = m_themeGroup->checkedAction()) {
        if (current->data().toInt() != activeTheme)
            current->setChecked(false);
    }
    for (QAction *action : m_themeGroup->actions()) {
        if (action->data().toInt() == activeTheme) {
            action->setChecked(true);
            break;
        }
    }

    // ---- 播放器信号 ----
    connect(m_controller, &MpvController::positionChanged, this, &MainWindow::updatePosition);
    connect(m_controller, &MpvController::durationChanged, this, &MainWindow::updateDuration);
    connect(m_controller, &MpvController::pauseChanged, this, &MainWindow::updatePlayButton);
    connect(m_controller, &MpvController::fileLoaded, this, &MainWindow::onFileLoaded);
    connect(m_controller, &MpvController::tracksChanged, this, &MainWindow::refreshTrackMenus);
    connect(m_controller, &MpvController::playbackFinished, this, &MainWindow::onPlaybackFinished);
    connect(m_controller, &MpvController::fileError, this, &MainWindow::onFileError);
    connect(m_controller, &MpvController::volumeChanged, this, [this](int volume) {
        m_volumeSlider->setValue(volume);
        if (m_mpris)
            m_mpris->setVolume(m_muted ? 0.0 : volume / 100.0);
    });
    connect(m_controller, &MpvController::muteChanged, this, [this](bool muted) {
        m_muted = muted;
        m_muteButton->setIcon(Icons::icon(muted ? Icons::Name::Muted : Icons::Name::Volume));
        m_muteButton->setToolTip(muted ? tr("取消静音 (M)") : tr("静音 (M)"));
        if (m_mpris)
            m_mpris->setVolume(muted ? 0.0 : m_volumeSlider->value() / 100.0);
    });

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &MainWindow::refreshIcons);

    connect(m_playButton, &QToolButton::clicked, this, &MainWindow::togglePause);
    auto *spaceShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    spaceShortcut->setContext(Qt::WindowShortcut);
    connect(spaceShortcut, &QShortcut::activated, this, &MainWindow::togglePause);
    auto *miniShortcut = new QShortcut(QKeySequence(Qt::Key_Q), this);
    miniShortcut->setContext(Qt::WindowShortcut);
    connect(miniShortcut, &QShortcut::activated, this, [this] { setMiniMode(!m_miniMode); });
    auto *pinShortcut = new QShortcut(QKeySequence(Qt::Key_P), this);
    pinShortcut->setContext(Qt::WindowShortcut);
    connect(pinShortcut, &QShortcut::activated, this, [this] { setAlwaysOnTop(!m_alwaysOnTop); });
    connect(m_miniButton, &QToolButton::clicked, this, [this] { setMiniMode(!m_miniMode); });
    connect(m_pinButton, &QToolButton::clicked, this, [this] { setAlwaysOnTop(!m_alwaysOnTop); });
    connect(prevButton, &QToolButton::clicked, this, [this] { playNext(-1); });
    connect(nextButton, &QToolButton::clicked, this, [this] { playNext(1); });
    connect(m_muteButton, &QToolButton::clicked, this, [this] { m_controller->setMute(!m_muted); });
    connect(m_volumeSlider, &QSlider::valueChanged, m_controller, &MpvController::setVolume);
    connect(m_speedCombo, &QComboBox::activated, this, [this](int index) {
        const double speed = m_speedCombo->itemData(index).toDouble();
        if (index != m_customSpeedItemIndex && m_customSpeedItemIndex >= 0) {
            m_speedCombo->removeItem(m_customSpeedItemIndex);
            m_customSpeedItemIndex = -1;
        }
        applySpeed(speed);
    });
    connect(m_fullscreenButton, &QToolButton::clicked, this, [this] { setFullscreen(!m_fullscreen); });

    connect(m_seekSlider, &QSlider::sliderPressed, this, [this] { m_isSeeking = true; });
    connect(m_seekSlider, &QSlider::sliderMoved, this, [this](int) {
        m_isSeeking = true;
        updateTimeLabel();
    });
    connect(m_seekSlider, &QSlider::sliderReleased, this, &MainWindow::seekFromSlider);
    refreshTrackMenus();
}

void MainWindow::setupMpris()
{
    m_mpris = new MprisService(this);
    if (!m_mpris->isRegistered())
        return;

    connect(m_mpris, &MprisService::playRequested, this, [this] {
        if (!m_currentPath.isEmpty())
            m_controller->setPaused(false);
    });
    connect(m_mpris, &MprisService::pauseRequested, this, [this] {
        if (!m_currentPath.isEmpty())
            m_controller->setPaused(true);
    });
    connect(m_mpris, &MprisService::playPauseRequested, this, [this] {
        if (!m_currentPath.isEmpty())
            togglePause();
    });
    connect(m_mpris, &MprisService::stopRequested, this, &MainWindow::stopPlayback);
    connect(m_mpris, &MprisService::nextRequested, this, [this] { playNext(1); });
    connect(m_mpris, &MprisService::previousRequested, this, [this] { playNext(-1); });
    connect(m_mpris, &MprisService::seekRequested, this, [this](qint64 offsetUs) {
        if (!m_currentPath.isEmpty())
            seekBy(offsetUs / 1000000.0);
    });
    connect(m_mpris, &MprisService::setPositionRequested, this, [this](qint64 positionUs) {
        if (!m_currentPath.isEmpty()) {
            const double target = positionUs / 1000000.0;
            m_controller->seek(target, true);
            m_mpris->notifySeeked(positionUs);
        }
    });
    connect(m_mpris, &MprisService::openUriRequested, this, [this](const QString &uri) {
        const QString path = QUrl(uri).toLocalFile();
        if (!path.isEmpty())
            addPaths({path}, true);
    });
    connect(m_mpris, &MprisService::raiseRequested, this, [this] {
        if (!m_fullscreen && !m_miniMode)
            showNormal();
        show();
        raise();
        activateWindow();
    });
    connect(m_mpris, &MprisService::quitRequested, this, &QWidget::close);
    connect(m_mpris, &MprisService::volumeChangeRequested, this, [this](double volume) {
        if (m_muted)
            m_controller->setMute(false);
        m_volumeSlider->setValue(qBound(0, qRound(volume * 100.0), 100));
    });
    connect(m_mpris, &MprisService::rateChangeRequested, this, &MainWindow::applySpeed);
    connect(m_mpris, &MprisService::fullscreenChangeRequested, this, &MainWindow::setFullscreen);
}

void MainWindow::updateMprisPlaybackState()
{
    if (!m_mpris)
        return;
    if (m_currentPath.isEmpty())
        m_mpris->setPlaybackStatus(QStringLiteral("Stopped"));
    else
        m_mpris->setPlaybackStatus(m_paused ? QStringLiteral("Paused")
                                            : QStringLiteral("Playing"));
}

void MainWindow::buildPlaylistPanel()
{
    m_playlistPanel = new PlaylistPanel(this);
    m_model = m_playlistPanel->model();
    m_model->setHistoryStore(&m_history);
    addDockWidget(Qt::RightDockWidgetArea, m_playlistPanel);
    resizeDocks({m_playlistPanel}, {320}, Qt::Horizontal);

    connect(m_playlistPanel, &PlaylistPanel::itemActivated, this, &MainWindow::playIndex);
    connect(m_playlistPanel, &PlaylistPanel::navigatedBack, this, [this] {
        m_currentFlatIndex = -1;
    });
    connect(m_playlistPanel, &PlaylistPanel::newPlaylistRequested, this, &MainWindow::newPlaylist);
    connect(m_playlistPanel, &PlaylistPanel::renamePlaylistRequested, this, &MainWindow::renamePlaylist);
    connect(m_playlistPanel, &PlaylistPanel::deletePlaylistRequested, this, &MainWindow::deletePlaylist);
    connect(m_playlistPanel, &PlaylistPanel::playlistSelected, this, &MainWindow::switchPlaylist);
    connect(m_playlistPanel, &PlaylistPanel::itemsEdited, this, &MainWindow::saveSoon);
    connect(m_playlistPanel, &PlaylistPanel::lockChanged, this, [this](bool) { saveSoon(); });
    connect(m_playlistPanel, &PlaylistPanel::togglePauseRequested, this, &MainWindow::togglePause);
    connect(m_playlistPanel, &PlaylistPanel::speedStepRequested, this, &MainWindow::stepSpeed);
    connect(m_playlistPanel, &PlaylistPanel::speedResetRequested, this, [this] { applySpeed(1.0); });
}

void MainWindow::openFilesDialog()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("打开视频文件"), QDir::homePath(),
        tr("视频文件 (*.mp4 *.mkv *.webm *.avi *.mov *.flv *.wmv *.m4v *.ts *.mpg *.mpeg "
           "*.3gp *.rm *.rmvb *.mp3 *.flac *.aac *.ogg *.wav *.m4a);;所有文件 (*)"));
    if (!files.isEmpty())
        addPaths(files, true);
}

void MainWindow::openDirectoryDialog()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("选择要添加的目录"));
    if (!dir.isEmpty())
        addPaths({dir}, false);
}

void MainWindow::addPaths(const QStringList &paths, bool playFirst)
{
    const int firstNewIndex = m_model->playableCount();
    bool addedFile = false;
    const int targetList = m_currentListIndex;
    const QString targetFolder = m_model->currentFolderPath();

    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            scanDirectoryAsync(path, false, tr("正在添加目录"), false,
                               [this, playFirst, firstNewIndex, targetList, targetFolder]
                               (const QJsonArray &items, bool cancelled) {
                if (cancelled || targetList != m_currentListIndex
                    || targetFolder != m_model->currentFolderPath()) {
                    return;
                }
                if (m_model->addItems(items) > 0) {
                    saveSoon();
                    if (playFirst && m_model->playableCount() > firstNewIndex)
                        playFlat(firstNewIndex);
                }
            });
        } else if (info.isFile()) {
            const QString canonical = info.canonicalFilePath();
            if (!canonical.isEmpty()) {
                m_model->addFile(canonical);
                addedFile = true;
            }
        }
    }

    if (addedFile) {
        saveSoon();
        if (playFirst && m_model->playableCount() > firstNewIndex)
            playFlat(firstNewIndex);
    }
}

void MainWindow::scanDirectoryAsync(
    const QString &dirPath, bool recursive, const QString &title, bool showProgress,
    const std::function<void(const QJsonArray &, bool)> &callback)
{
    auto *scanner = new DirectoryScanner(this);
    QProgressDialog *progress = nullptr;
    if (showProgress) {
        progress = new QProgressDialog(title, tr("取消"), 0, 0, this);
        progress->setWindowModality(Qt::WindowModal);
        progress->setAutoClose(false);
        progress->setAutoReset(false);
        progress->setMinimumDuration(120);
        progress->setValue(0);
        connect(progress, &QProgressDialog::canceled, scanner, &DirectoryScanner::cancel);
    }

    connect(scanner, &DirectoryScanner::progress, this,
            [this, progress, title](int directories, int files, const QString &currentPath) {
        const QString message = tr("%1：已扫描 %2 个目录、%3 个文件")
                                    .arg(title).arg(directories).arg(files);
        statusBar()->showMessage(message);
        if (progress) {
            const QFontMetrics metrics = progress->fontMetrics();
            const QString elidedPath = metrics.elidedText(
                currentPath, Qt::ElideMiddle, qMax(240, qMin(520, width() / 2)));
            progress->setLabelText(message + QLatin1Char('\n') + elidedPath);
        }
    });
    connect(scanner, &DirectoryScanner::finished, this,
            [this, scanner, progress, callback](const QJsonArray &items, int, bool cancelled) {
        if (progress) {
            progress->close();
            progress->deleteLater();
        }
        statusBar()->clearMessage();
        callback(items, cancelled);
        scanner->deleteLater();
    });

    if (!scanner->start(dirPath, recursive)) {
        if (progress) {
            progress->close();
            progress->deleteLater();
        }
        scanner->deleteLater();
        callback({}, true);
    }
}

void MainWindow::startDefaultLibraryScan(int documentIndex)
{
    if (documentIndex < 0 || documentIndex >= m_documents.size())
        return;
    if (m_documents.at(documentIndex).name != tr("默认列表")
        || !m_documents.at(documentIndex).items.isEmpty()) {
        return;
    }

    scanDirectoryAsync(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
                       false, tr("正在扫描视频目录"), false,
                       [this, documentIndex](const QJsonArray &items, bool cancelled) {
        if (cancelled || documentIndex < 0 || documentIndex >= m_documents.size())
            return;
        if (m_documents.at(documentIndex).name != tr("默认列表")
            || !m_documents.at(documentIndex).items.isEmpty()) {
            return;
        }
        m_documents[documentIndex].items = items;
        if (documentIndex == m_currentListIndex) {
            m_model->setItems(items);
            m_model->setCurrentPath(m_currentPath);
            updatePlaylistNavigation();
        }
        saveSoon();
    });
}

void MainWindow::ensureCurrentFolderScanned()
{
    if (!m_model->currentFolderNeedsScan())
        return;
    const QString folderPath = m_model->currentFolderPath();
    if (folderPath.isEmpty())
        return;
    const int targetList = m_currentListIndex;
    scanDirectoryAsync(folderPath, false, tr("正在扫描文件夹"), true,
                       [this, targetList, folderPath](const QJsonArray &items, bool cancelled) {
        if (cancelled || targetList != m_currentListIndex
            || folderPath != m_model->currentFolderPath()) {
            return;
        }
        m_model->setCurrentFolderItems(items);
        saveSoon();
    });
}

void MainWindow::newPlaylist()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("新建播放列表"));
    auto *form = new QFormLayout(&dialog);

    auto *nameEdit = new QLineEdit(&dialog);
    nameEdit->setPlaceholderText(tr("不填则使用目录名"));
    form->addRow(tr("列表名称："), nameEdit);

    auto *dirEdit = new QLineEdit(&dialog);
    dirEdit->setText(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    auto *browseButton = new QPushButton(tr("浏览…"), &dialog);
    auto *dirLayout = new QHBoxLayout;
    dirLayout->setContentsMargins(0, 0, 0, 0);
    dirLayout->addWidget(dirEdit, 1);
    dirLayout->addWidget(browseButton);
    form->addRow(tr("目录文件夹："), dirLayout);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("创建"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    form->addRow(buttons);

    connect(browseButton, &QPushButton::clicked, &dialog, [this, &dialog, dirEdit, nameEdit] {
        const QString dir = QFileDialog::getExistingDirectory(
            &dialog, tr("选择列表目录"), dirEdit->text());
        if (dir.isEmpty())
            return;
        dirEdit->setText(dir);
        if (nameEdit->text().trimmed().isEmpty())
            nameEdit->setText(QFileInfo(dir).fileName());
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QFileInfo dirInfo(dirEdit->text().trimmed());
    const QString canonical = dirInfo.canonicalFilePath();
    if (!dirInfo.exists() || !dirInfo.isDir() || canonical.isEmpty()) {
        QMessageBox::warning(this, tr("新建播放列表"), tr("请选择有效的目录文件夹。"));
        return;
    }

    const QString baseName = dirInfo.fileName().isEmpty() ? tr("新建列表") : dirInfo.fileName();
    const QString requestedName = nameEdit->text().trimmed().isEmpty()
        ? baseName : nameEdit->text().trimmed();
    for (const PlaylistDocument &existing : m_documents) {
        if (existing.name == requestedName) {
            QMessageBox::information(this, tr("新建播放列表"), tr("已存在同名列表。"));
            return;
        }
    }

    scanDirectoryAsync(canonical, false, tr("正在扫描“%1”").arg(requestedName), true,
                       [this, requestedName](const QJsonArray &items, bool cancelled) {
        if (cancelled)
            return;
        for (const PlaylistDocument &existing : m_documents) {
            if (existing.name == requestedName) {
                QMessageBox::information(this, tr("新建播放列表"), tr("已存在同名列表。"));
                return;
            }
        }
        syncCurrentList();
        PlaylistDocument doc;
        doc.name = requestedName;
        doc.items = items;
        m_documents.append(doc);
        m_currentListIndex = -1;
        switchPlaylist(m_documents.size() - 1);
        statusBar()->showMessage(tr("已创建列表“%1”").arg(requestedName), 4000);
    });
}

void MainWindow::renamePlaylist()
{
    if (m_currentListIndex < 0)
        return;
    syncCurrentList();
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("重命名播放列表"), tr("列表名称："), QLineEdit::Normal,
        m_documents.at(m_currentListIndex).name, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    for (int i = 0; i < m_documents.size(); ++i) {
        if (i != m_currentListIndex && m_documents.at(i).name == name) {
            QMessageBox::information(this, tr("重命名播放列表"), tr("已存在同名列表。"));
            return;
        }
    }
    m_documents[m_currentListIndex].name = name;
    m_playlistPanel->setDocuments(m_documents, m_currentListIndex);
    saveSoon();
}

void MainWindow::deletePlaylist()
{
    if (m_currentListIndex < 0)
        return;
    const auto ret = QMessageBox::question(
        this, tr("删除播放列表"),
        tr("确定删除列表“%1”吗？此操作不会删除磁盘文件。")
            .arg(m_documents.at(m_currentListIndex).name));
    if (ret != QMessageBox::Yes)
        return;

    m_documents.removeAt(m_currentListIndex);
    if (m_documents.isEmpty())
        m_documents.append(makeDefaultDocument());
    const int next = qMin(m_currentListIndex, m_documents.size() - 1);
    m_currentListIndex = -1;
    switchPlaylist(next);
    if (m_documents.at(next).name == tr("默认列表") && m_documents.at(next).items.isEmpty())
        startDefaultLibraryScan(next);
}

void MainWindow::switchPlaylist(int index)
{
    if (index < 0 || index >= m_documents.size())
        return;
    if (m_currentListIndex == index) {
        m_playlistPanel->setDocuments(m_documents, index);
        return;
    }

    syncCurrentList();
    m_currentListIndex = index;
    m_model->setItems(m_documents.at(index).items);
    m_model->setCurrentPath(m_currentPath);
    updatePlaylistNavigation();
    m_playlistPanel->clearSelection();
    m_playlistPanel->setDocuments(m_documents, index);

    m_currentFlatIndex = m_currentPath.isEmpty()
        ? -1 : m_model->firstFlatIndexOfPath(m_currentPath);

    saveSoon();
}

void MainWindow::updatePlaylistNavigation()
{
    m_playlistPanel->refreshNavigation();
}

void MainWindow::setPlaylistLocked(bool locked)
{
    m_playlistPanel->setAutoHideAllowed(!m_fullscreen && !m_miniMode);
    m_playlistPanel->setLocked(locked);
    saveSoon();
}

PlaylistDocument MainWindow::makeDefaultDocument() const
{
    PlaylistDocument doc;
    doc.name = tr("默认列表");
    return doc;
}

void MainWindow::syncCurrentList()
{
    if (m_currentListIndex >= 0 && m_currentListIndex < m_documents.size())
        m_documents[m_currentListIndex].items = m_model->rootItems();
}

QString MainWindow::uniqueListName(const QString &base) const
{
    QString candidate = base;
    int suffix = 2;
    while (std::any_of(m_documents.begin(), m_documents.end(),
                       [&candidate](const PlaylistDocument &doc) {
                           return doc.name == candidate;
                       })) {
        candidate = QStringLiteral("%1 (%2)").arg(base).arg(suffix++);
    }
    return candidate;
}

void MainWindow::importPlaylist()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this, tr("导入播放列表"), QDir::homePath(),
        tr("播放列表 (*.m3u *.m3u8 *.pls);;所有文件 (*)"));
    if (filePath.isEmpty())
        return;

    const QStringList entries = parsePlaylistFile(filePath);
    if (entries.isEmpty()) {
        QMessageBox::information(this, tr("导入播放列表"), tr("文件中没有可导入的本地媒体。"));
        return;
    }

    syncCurrentList();
    PlaylistDocument doc;
    doc.name = uniqueListName(QFileInfo(filePath).completeBaseName());
    m_documents.append(doc);
    m_currentListIndex = -1;
    switchPlaylist(m_documents.size() - 1);
    for (const QString &path : entries)
        m_model->addFile(path);
    saveSoon();
    statusBar()->showMessage(tr("已导入 %1 个文件到列表“%2”")
                                .arg(entries.size()).arg(doc.name), 5000);
}

void MainWindow::exportPlaylist()
{
    const QStringList paths = m_model->allFilePaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, tr("导出播放列表"), tr("当前列表没有可导出的文件。"));
        return;
    }

    const QString defaultName = m_currentListIndex >= 0
        ? m_documents.at(m_currentListIndex).name + QStringLiteral(".m3u")
        : QStringLiteral("playlist.m3u");
    const QString defaultPath = QDir(QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation)).absoluteFilePath(defaultName);
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("导出播放列表"), defaultPath,
        tr("M3U 播放列表 (*.m3u);;PLS 播放列表 (*.pls)"));
    if (filePath.isEmpty())
        return;

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("导出播放列表"), tr("无法写入目标文件。"));
        return;
    }

    QTextStream out(&file);
    const bool isPls = QFileInfo(filePath).suffix().compare(QLatin1String("pls"), Qt::CaseInsensitive) == 0;
    if (isPls)
        out << "[playlist]\n";
    else
        out << "#EXTM3U\n";

    for (int i = 0; i < paths.size(); ++i) {
        const QString &path = paths.at(i);
        const double duration = m_history.value(path).duration;
        const int length = duration > 0 ? qRound(duration) : -1;
        const QString title = QFileInfo(path).completeBaseName();
        if (isPls) {
            out << "File" << i + 1 << '=' << path << '\n';
            out << "Length" << i + 1 << '=' << length << '\n';
            out << "Title" << i + 1 << '=' << title << '\n';
        } else {
            out << "#EXTINF:" << length << ',' << title << '\n';
            out << path << '\n';
        }
    }
    if (isPls)
        out << "NumberOfEntries=" << paths.size() << "\nVersion=2\n";

    if (!file.commit()) {
        QMessageBox::warning(this, tr("导出播放列表"), tr("保存播放列表失败。"));
        return;
    }
    statusBar()->showMessage(tr("已导出 %1 个文件").arg(paths.size()), 4000);
}

void MainWindow::playIndex(const QModelIndex &index)
{
    if (m_model->isFolder(index)) {
        if (m_model->enterFolder(index)) {
            m_currentFlatIndex = -1;
            updatePlaylistNavigation();
            ensureCurrentFolderScanned();
            saveSoon();
        }
    } else if (m_model->isFile(index)) {
        playFlat(m_model->flatIndexOf(index));
    }
}

void MainWindow::playFlat(int flatIndex)
{
    QStandardItem *item = m_model->fileItemAt(flatIndex);
    if (!item)
        return;

    m_currentFlatIndex = flatIndex;
    m_currentPath = item->data(PlaylistModel::PathRole).toString();
    m_model->setCurrentPath(m_currentPath);
    PlaybackHistory &history = m_history[m_currentPath];
    history.lastPlayed = QDateTime::currentDateTime();

    m_pendingResume = (history.lastPosition > kResumeMinSeconds
                       && (history.duration <= 0
                           || history.lastPosition < history.duration - kResumeTailSeconds))
        ? history.lastPosition : 0.0;

    m_playlistPanel->selectItem(item);
    m_controller->openFile(m_currentPath);
    setWindowTitle(tr("%1 - YijiuPlayer").arg(item->text()));
    if (m_mpris) {
        m_mpris->setMetadata(item->text(), QUrl::fromLocalFile(m_currentPath).toString());
        m_mpris->setPosition(0);
        m_mpris->setCanGoNext(m_model->playableCount() > 0);
        m_mpris->setCanGoPrevious(m_model->playableCount() > 0);
        updateMprisPlaybackState();
    }
    saveSoon();
}

void MainWindow::playNext(int delta)
{
    const int count = m_model->playableCount();
    if (count == 0)
        return;

    int current = m_currentFlatIndex;
    if (current < 0 || current >= count)
        current = m_currentPath.isEmpty() ? -1 : m_model->firstFlatIndexOfPath(m_currentPath);
    const int next = (current < 0) ? 0 : current + delta;
    if (next >= 0 && next < count) {
        playFlat(next);
    } else if (current >= 0) {
        stopPlayback();
    }
}

void MainWindow::stopPlayback()
{
    m_controller->stop();
    m_currentPath.clear();
    m_model->setCurrentPath(QString());
    m_currentFlatIndex = -1;
    m_position = 0.0;
    m_duration = 0.0;
    m_pendingResume = 0.0;
    m_seekSlider->setValue(0);
    m_seekSlider->setDuration(0.0);
    setWindowTitle(QStringLiteral("YijiuPlayer"));
    updateTimeLabel();
    if (m_mpris) {
        m_mpris->clearMetadata();
        updateMprisPlaybackState();
    }
}

void MainWindow::seekBy(double seconds)
{
    m_controller->seek(seconds, false);
    if (m_mpris)
        m_mpris->notifySeeked(qRound64((m_position + seconds) * 1000000.0));
}

void MainWindow::togglePause()
{
    m_controller->setPaused(!m_paused);
}

void MainWindow::updatePlayButton(bool paused)
{
    m_paused = paused;
    m_playButton->setIcon(Icons::icon(paused ? Icons::Name::Play : Icons::Name::Pause));
    updateMprisPlaybackState();
}

void MainWindow::updatePosition(double seconds)
{
    m_position = seconds;
    if (m_mpris)
        m_mpris->setPosition(qRound64(seconds * 1000000.0));
    if (!m_currentPath.isEmpty()) {
        m_history[m_currentPath].lastPosition = seconds;
        m_model->notifyHistory(m_currentPath);
        saveSoon();
    }
    if (!m_isSeeking && m_duration > 0)
        m_seekSlider->setValue(qRound(seconds / m_duration * m_seekSlider->maximum()));
    updateTimeLabel();
}

void MainWindow::updateDuration(double seconds)
{
    m_duration = seconds;
    m_seekSlider->setDuration(seconds);
    if (m_mpris)
        m_mpris->setDuration(qRound64(seconds * 1000000.0));
    if (m_duration > 0 && !m_currentPath.isEmpty()) {
        m_history[m_currentPath].duration = m_duration;
        m_model->notifyHistory(m_currentPath);
    }
    updateTimeLabel();
}

void MainWindow::updateTimeLabel()
{
    double shown = m_position;
    if (m_isSeeking && m_duration > 0)
        shown = m_seekSlider->value() / double(m_seekSlider->maximum()) * m_duration;
    m_timeLabel->setText(formatTime(shown) + QLatin1String(" / ") + formatTime(m_duration));
}

void MainWindow::seekFromSlider()
{
    m_isSeeking = false;
    if (m_duration > 0) {
        const double target = m_seekSlider->value() / double(m_seekSlider->maximum()) * m_duration;
        m_controller->seek(target, true);
        if (m_mpris)
            m_mpris->notifySeeked(qRound64(target * 1000000.0));
    }
    updateTimeLabel();
}

void MainWindow::onFileLoaded()
{
    refreshTrackMenus();
    if (m_pendingResume > 0) {
        m_controller->seek(m_pendingResume, true);
        if (m_mpris)
            m_mpris->notifySeeked(qRound64(m_pendingResume * 1000000.0));
        m_pendingResume = 0;
    }
}

void MainWindow::refreshTrackMenus()
{
    if (!m_audioMenu || !m_subtitleMenu)
        return;

    const auto populate = [this](QMenu *menu, const QString &type) {
        menu->clear();
        const QVector<MediaTrack> available = m_controller->tracks(type);
        if (available.isEmpty()) {
            QAction *empty = menu->addAction(type == QLatin1String("audio")
                                                 ? tr("无可用音轨") : tr("无可用字幕"));
            empty->setEnabled(false);
            return;
        }

        const int selected = m_controller->selectedTrackId(type);
        QAction *off = menu->addAction(type == QLatin1String("audio")
                                           ? tr("关闭音频") : tr("无字幕"));
        off->setCheckable(true);
        off->setChecked(selected < 0);
        connect(off, &QAction::triggered, this, [this, type] {
            m_controller->selectTrack(type, -1);
            refreshTrackMenus();
        });

        for (const MediaTrack &track : available) {
            QString label = track.title;
            if (label.isEmpty())
                label = track.language;
            if (label.isEmpty())
                label = tr("轨道 %1").arg(track.id);
            if (!track.language.isEmpty() && label != track.language)
                label += QStringLiteral(" (%1)").arg(track.language);
            if (!track.codec.isEmpty())
                label += QStringLiteral(" · %1").arg(track.codec);
            QAction *action = menu->addAction(label);
            action->setCheckable(true);
            action->setChecked(track.selected);
            const int trackId = track.id;
            connect(action, &QAction::triggered, this, [this, type, trackId] {
                m_controller->selectTrack(type, trackId);
                refreshTrackMenus();
            });
        }
    };

    populate(m_audioMenu, QStringLiteral("audio"));
    populate(m_subtitleMenu, QStringLiteral("sub"));
}

void MainWindow::onPlaybackFinished()
{
    if (!m_currentPath.isEmpty()) {
        m_history[m_currentPath].lastPosition = 0.0;
        m_model->notifyHistory(m_currentPath);
    }
    saveSoon();
    playNext(1);
}

void MainWindow::onFileError(const QString &message)
{
    m_pendingResume = 0;
    statusBar()->showMessage(tr("播放失败：%1").arg(message), 8000);
}

void MainWindow::applySpeed(double speed)
{
    m_speed = qBound(0.1, speed, 10.0);

    int presetIndex = -1;
    for (int i = 0; i < m_speedCombo->count(); ++i) {
        if (i == m_customSpeedItemIndex)
            continue;
        if (qAbs(m_speedCombo->itemData(i).toDouble() - m_speed) < 1e-6) {
            presetIndex = i;
            break;
        }
    }

    if (presetIndex >= 0) {
        if (m_customSpeedItemIndex >= 0) {
            m_speedCombo->removeItem(m_customSpeedItemIndex);
            m_customSpeedItemIndex = -1;
        }
        m_speedCombo->setCurrentIndex(presetIndex);
    } else {
        const QString text = QStringLiteral("%1x").arg(m_speed, 0, 'f', 1);
        if (m_customSpeedItemIndex >= 0) {
            m_speedCombo->setItemText(m_customSpeedItemIndex, text);
            m_speedCombo->setItemData(m_customSpeedItemIndex, m_speed);
        } else {
            m_speedCombo->addItem(text, m_speed);
            m_customSpeedItemIndex = m_speedCombo->count() - 1;
        }
        m_speedCombo->setCurrentIndex(m_customSpeedItemIndex);
    }
    m_controller->setSpeed(m_speed);
    if (m_mpris)
        m_mpris->setRate(m_speed);
}

void MainWindow::stepSpeed(int delta)
{
    const double base = std::round(m_speed * 10.0) / 10.0;
    applySpeed(base + delta * 0.1);
}

void MainWindow::setFullscreen(bool on)
{
    if (m_fullscreen == on)
        return;
    if (on && m_miniMode)
        setMiniMode(false);
    m_fullscreen = on;

    if (on) {
        m_playlistPanel->setAutoHideAllowed(false);
        menuBar()->hide();
        m_fullscreenButton->setIcon(Icons::icon(Icons::Name::ExitFullscreen));
        m_fullscreenButton->setToolTip(tr("退出全屏 (F / Esc)"));
        showFullScreen();
        m_hideControlsTimer->start(3000);
    } else {
        m_hideControlsTimer->stop();
        m_controls->show();
        if (m_cursorBlanked) {
            QApplication::restoreOverrideCursor();
            m_cursorBlanked = false;
        }
        m_playlistPanel->setAutoHideAllowed(true);
        menuBar()->show();
        m_fullscreenButton->setIcon(Icons::icon(Icons::Name::Fullscreen));
        m_fullscreenButton->setToolTip(tr("全屏 (F / 双击 / Esc 退出)"));
        showNormal();
    }
    if (m_mpris)
        m_mpris->setFullscreen(on);
}

void MainWindow::setMiniMode(bool on)
{
    if (m_miniMode == on)
        return;

    if (m_fullscreen) {
        m_fullscreen = false;
        m_hideControlsTimer->stop();
        if (m_cursorBlanked) {
            QApplication::restoreOverrideCursor();
            m_cursorBlanked = false;
        }
        if (m_mpris)
            m_mpris->setFullscreen(false);
    }

    m_miniMode = on;
    if (on) {
        m_savedGeometry = saveGeometry();
        m_playlistPanel->setAutoHideAllowed(false);
        menuBar()->hide();
        statusBar()->hide();
        m_speedCombo->hide();
        m_muteButton->hide();
        m_volumeSlider->hide();
        m_fullscreenButton->hide();
        m_seekSlider->setMinimumWidth(60);
        m_controls->show();

        setMinimumSize(320, 200);
        if (windowState() & Qt::WindowMaximized) {
            // 最大化时 resize 只修改还原尺寸而不改变当前大小；
            // 先隐藏并清除最大化状态，设置小窗尺寸后再显示
            const QPoint topLeft = pos();
            hide();
            setWindowState(Qt::WindowNoState);
            move(topLeft);
            resize(480, 300);
            show();
        } else {
            resize(480, 300);
        }
    } else {
        menuBar()->show();
        statusBar()->show();
        m_speedCombo->show();
        m_muteButton->show();
        m_volumeSlider->show();
        m_fullscreenButton->show();
        m_seekSlider->setMinimumWidth(0);
        setMinimumSize(0, 0);
        m_playlistPanel->setAutoHideAllowed(true);
        if (!m_savedGeometry.isEmpty())
            restoreGeometry(m_savedGeometry);  // 同时恢复进入迷你模式前的最大化/普通状态
        else
            showNormal();
    }
    m_miniAction->setChecked(on);
    m_miniButton->setToolTip(on ? tr("退出迷你模式 (Q / Esc)") : tr("迷你模式 (Q)"));
    saveSoon();
}

void MainWindow::setAlwaysOnTop(bool on)
{
    if (m_alwaysOnTop == on)
        return;
    m_alwaysOnTop = on;
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (m_fullscreen)
        showFullScreen();
    else
        showNormal();
    m_pinButton->setChecked(on);
    refreshIcons();
    m_pinButton->setToolTip(on ? tr("取消窗口置顶 (P)") : tr("窗口置顶 (P)"));
    m_pinAction->setChecked(on);
    saveSoon();
}

void MainWindow::setTheme(ThemeManager::Mode mode)
{
    ThemeManager::instance().setMode(mode);
    saveSoon();
}

void MainWindow::refreshIcons()
{
    const bool muted = m_muted;
    m_muteButton->setIcon(Icons::icon(muted ? Icons::Name::Muted : Icons::Name::Volume));
    m_pinButton->setIcon(Icons::icon(m_alwaysOnTop ? Icons::Name::PinFilled : Icons::Name::Pin,
                                     m_alwaysOnTop ? QColor(59, 130, 246) : QColor()));
    m_miniButton->setIcon(Icons::icon(Icons::Name::Mini));
    m_fullscreenButton->setIcon(Icons::icon(m_fullscreen ? Icons::Name::ExitFullscreen
                                                         : Icons::Name::Fullscreen));
    updatePlayButton(m_paused);
    if (m_model)
        m_model->refreshAppearance();
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Space:
        togglePause();
        break;
    case Qt::Key_Left:
        seekBy(-5);
        break;
    case Qt::Key_Right:
        seekBy(5);
        break;
    case Qt::Key_Up:
        m_volumeSlider->setValue(m_volumeSlider->value() + 5);
        break;
    case Qt::Key_Down:
        m_volumeSlider->setValue(m_volumeSlider->value() - 5);
        break;
    case Qt::Key_M:
        m_controller->setMute(!m_muted);
        break;
    case Qt::Key_F:
        setFullscreen(!m_fullscreen);
        break;
    case Qt::Key_Escape:
        if (m_fullscreen)
            setFullscreen(false);
        else if (m_miniMode)
            setMiniMode(false);
        break;
    case Qt::Key_BracketLeft:
    case Qt::Key_X:
        stepSpeed(-1);
        break;
    case Qt::Key_BracketRight:
    case Qt::Key_C:
        stepSpeed(1);
        break;
    case Qt::Key_Z:
        applySpeed(1.0);
        break;
    default:
        QMainWindow::keyPressEvent(event);
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const bool centralSurface = watched == centralWidget() || watched == m_video
                                || watched == m_controls;
    if (centralSurface && !m_fullscreen && !m_miniMode) {
        if (event->type() == QEvent::MouseMove)
            m_playlistPanel->updateHover(QCursor::pos());
        else if (event->type() == QEvent::Leave)
            m_playlistPanel->updateHover(QCursor::pos());
    }

    if (watched == m_video && event->type() == QEvent::MouseButtonRelease) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            if (m_ignoreNextVideoRelease)
                m_ignoreNextVideoRelease = false;
            else
                m_videoClickTimer->start();
            return true;
        }
    }
    if (watched == m_video && event->type() == QEvent::MouseButtonDblClick) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            m_videoClickTimer->stop();
            m_ignoreNextVideoRelease = true;
            setFullscreen(!m_fullscreen);
            return true;
        }
    }
    if (m_fullscreen && event->type() == QEvent::MouseMove
        && (watched == m_video || watched == m_controls)) {
        if (m_cursorBlanked) {
            QApplication::restoreOverrideCursor();
            m_cursorBlanked = false;
        }
        m_controls->show();
        m_hideControlsTimer->start(3000);
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    if (!paths.isEmpty()) {
        addPaths(paths, true);
        event->acceptProposedAction();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    QMainWindow::closeEvent(event);
}

QString MainWindow::settingsFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/yijiuplayer.json");
}

void MainWindow::loadSettings()
{
    QFile file(settingsFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        m_documents.append(makeDefaultDocument());
        m_currentListIndex = -1;
        switchPlaylist(0);
        startDefaultLibraryScan(0);
        return;
    }

    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    restoreGeometry(QByteArray::fromBase64(o.value(QStringLiteral("geometry")).toString().toLatin1()));
    restoreState(QByteArray::fromBase64(o.value(QStringLiteral("windowState")).toString().toLatin1()));
    const SettingsCodec::DecodedPlaylists decoded =
        SettingsCodec::decodePlaylists(o, tr("默认列表"));
    m_history = decoded.history;
    m_documents = decoded.documents;
    if (SettingsCodec::pruneHistory(m_history, SettingsCodec::referencedPaths(m_documents)) > 0)
        saveSoon();

    if (m_documents.isEmpty())
        m_documents.append(makeDefaultDocument());

    m_currentListIndex = -1;
    const int initial = qBound(0, o.value(QStringLiteral("currentPlaylist")).toInt(0),
                               m_documents.size() - 1);
    switchPlaylist(initial);
    if (m_documents.at(initial).name == tr("默认列表")
        && m_documents.at(initial).items.isEmpty()) {
        startDefaultLibraryScan(initial);
    }
    setPlaylistLocked(o.value(QStringLiteral("playlistLocked")).toBool(true));

    m_volumeSlider->setValue(qBound(0, o.value(QStringLiteral("volume")).toInt(100), 100));
    m_controller->setMute(o.value(QStringLiteral("muted")).toBool(false));
    applySpeed(o.value(QStringLiteral("speed")).toDouble(1.0));
    setAlwaysOnTop(o.value(QStringLiteral("alwaysOnTop")).toBool(false));
}

void MainWindow::saveSettings()
{
    syncCurrentList();
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));

    QJsonArray playlists;
    for (const PlaylistDocument &doc : m_documents) {
        QJsonObject object;
        object[QStringLiteral("name")] = doc.name;
        object[QStringLiteral("items")] = doc.items;
        playlists.append(object);
    }

    const QByteArray geometry = (m_miniMode && !m_savedGeometry.isEmpty())
        ? m_savedGeometry : saveGeometry();

    QJsonObject o;
    o[QStringLiteral("playlistVersion")] = 2;
    o[QStringLiteral("geometry")] = QString::fromLatin1(geometry.toBase64());
    o[QStringLiteral("windowState")] = QString::fromLatin1(saveState().toBase64());
    o[QStringLiteral("volume")] = m_volumeSlider->value();
    o[QStringLiteral("muted")] = m_muted;
    o[QStringLiteral("speed")] = m_speed;
    o[QStringLiteral("currentPlaylist")] = m_currentListIndex;
    o[QStringLiteral("playlistLocked")] = m_playlistPanel->isLocked();
    o[QStringLiteral("alwaysOnTop")] = m_alwaysOnTop;
    o[QStringLiteral("theme")] = ThemeManager::modeToString(ThemeManager::instance().mode());
    o[QStringLiteral("playlists")] = playlists;
    o[QStringLiteral("history")] = SettingsCodec::historyToJson(m_history);

    QSaveFile file(settingsFilePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(o).toJson());
        file.commit();
    }
}

void MainWindow::saveSoon()
{
    if (m_saveTimer && !m_saveTimer->isActive())
        m_saveTimer->start(5000);
}

QString MainWindow::formatTime(double seconds)
{
    if (seconds < 0 || std::isnan(seconds))
        seconds = 0;
    const int total = int(seconds + 0.5);
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h)
               .arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QStringList MainWindow::parsePlaylistFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};

    QStringList lines;
    QTextStream stream(&file);
    while (!stream.atEnd())
        lines << stream.readLine();

    QStringList entries;
    const bool looksPls = QFileInfo(filePath).suffix().compare(
                              QLatin1String("pls"), Qt::CaseInsensitive) == 0
                          || (!lines.isEmpty()
                              && lines.first().trimmed().compare(QLatin1String("[playlist]"), Qt::CaseInsensitive) == 0);
    if (looksPls) {
        QMap<int, QString> numbered;
        const QRegularExpression re(QStringLiteral("^File\\s*(\\d+)\\s*=\\s*(.+)$"),
                                    QRegularExpression::CaseInsensitiveOption);
        for (const QString &line : lines) {
            const QRegularExpressionMatch match = re.match(line.trimmed());
            if (match.hasMatch())
                numbered.insert(match.captured(1).toInt(), match.captured(2).trimmed());
        }
        entries = numbered.values();
    } else {
        for (const QString &line : lines) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#')))
                entries.append(trimmed);
        }
    }

    QStringList result;
    const QString baseDir = QFileInfo(filePath).absolutePath();
    for (const QString &entry : entries) {
        const QString path = normalizeImportedPath(entry, baseDir);
        if (!path.isEmpty())
            result.append(path);
    }
    return result;
}

QString MainWindow::normalizeImportedPath(const QString &raw, const QString &baseDir)
{
    QString value = raw.trimmed();
    if (value.isEmpty())
        return {};
    const QUrl url(value);
    if (url.isLocalFile())
        value = url.toLocalFile();
    if (!QDir::isAbsolutePath(value))
        value = QDir(baseDir).absoluteFilePath(value);
    const QFileInfo info(value);
    return info.exists() && info.isFile() ? info.canonicalFilePath() : QString();
}
