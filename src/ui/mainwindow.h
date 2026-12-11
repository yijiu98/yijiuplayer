#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "core/playlistdocument.h"
#include "core/playlistmodel.h"
#include "thememanager.h"

#include <functional>

class MpvWidget;
class MpvController;
class MprisService;
class PlaylistPanel;
class QSlider;
class SeekSlider;
class QLabel;
class QToolButton;
class QComboBox;
class QMenu;
class QAction;
class QActionGroup;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

public slots:
    void addPaths(const QStringList &paths, bool playFirst);

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void openFilesDialog();
    void openDirectoryDialog();
    void importPlaylist();
    void exportPlaylist();
    void playIndex(const QModelIndex &index);
    void togglePause();
    void updatePosition(double seconds);
    void updateDuration(double seconds);
    void onFileLoaded();
    void onPlaybackFinished();
    void onFileError(const QString &message);
    void seekFromSlider();
    void saveSettings();

private:
    void buildUi();
    void buildPlaylistPanel();
    void setupMpris();
    void loadSettings();

    void newPlaylist();
    void renamePlaylist();
    void deletePlaylist();
    void switchPlaylist(int index);
    void syncCurrentList();
    void updatePlaylistNavigation();
    void setPlaylistLocked(bool locked);
    void startDefaultLibraryScan(int documentIndex);
    void ensureCurrentFolderScanned();
    void scanDirectoryAsync(const QString &dirPath, bool recursive,
                            const QString &title, bool showProgress,
                            const std::function<void(const QJsonArray &, bool)> &callback);
    void refreshTrackMenus();
    PlaylistDocument makeDefaultDocument() const;
    QString uniqueListName(const QString &base) const;

    void playFlat(int flatIndex);
    void playNext(int delta);
    void stopPlayback();
    void seekBy(double seconds);
    void setFullscreen(bool on);
    void setMiniMode(bool on);
    void setAlwaysOnTop(bool on);
    void setTheme(ThemeManager::Mode mode);
    void refreshIcons();
    void updatePlayButton(bool paused);
    void updateMprisPlaybackState();
    void applySpeed(double speed);
    void stepSpeed(int delta);
    void saveSoon();
    void updateTimeLabel();

    static QString formatTime(double seconds);
    static QString settingsFilePath();
    static QStringList parsePlaylistFile(const QString &filePath);
    static QString normalizeImportedPath(const QString &raw, const QString &baseDir);

    MpvWidget *m_video = nullptr;
    MpvController *m_controller = nullptr;
    MprisService *m_mpris = nullptr;
    PlaylistPanel *m_playlistPanel = nullptr;
    PlaylistModel *m_model = nullptr;

    QWidget *m_controls = nullptr;
    QToolButton *m_playButton = nullptr;
    QLabel *m_timeLabel = nullptr;
    SeekSlider *m_seekSlider = nullptr;
    QSlider *m_volumeSlider = nullptr;
    QToolButton *m_muteButton = nullptr;
    QComboBox *m_speedCombo = nullptr;
    QMenu *m_audioMenu = nullptr;
    QMenu *m_subtitleMenu = nullptr;
    QToolButton *m_pinButton = nullptr;
    QToolButton *m_miniButton = nullptr;
    QToolButton *m_fullscreenButton = nullptr;
    QAction *m_miniAction = nullptr;
    QAction *m_pinAction = nullptr;
    QActionGroup *m_themeGroup = nullptr;

    QVector<PlaylistDocument> m_documents;
    int m_currentListIndex = -1;
    PlaybackHistoryMap m_history;

    QString m_currentPath;
    int m_currentFlatIndex = -1;
    double m_pendingResume = 0.0;
    double m_duration = 0.0;
    double m_position = 0.0;
    double m_speed = 1.0;
    bool m_isSeeking = false;
    bool m_paused = false;
    bool m_muted = false;
    int m_customSpeedItemIndex = -1;
    bool m_fullscreen = false;
    bool m_miniMode = false;
    bool m_alwaysOnTop = false;
    QByteArray m_savedGeometry;
    bool m_cursorBlanked = false;
    bool m_ignoreNextVideoRelease = false;

    QTimer *m_saveTimer = nullptr;
    QTimer *m_hideControlsTimer = nullptr;
    QTimer *m_videoClickTimer = nullptr;
};

#endif // MAINWINDOW_H
