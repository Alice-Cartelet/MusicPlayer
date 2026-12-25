#pragma once
#include <QMainWindow>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QAudioBufferOutput>
#include <QElapsedTimer>
#include <QTimer>
#include <optional>
#include <QListView>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QHash>
#include <QSet>
#include "playlist.h"
#include "playlistmanager.h"
#include "lyricsoverlay.h"
#include "settingsdialog.h"
#include "minicontrolwindow.h"
#include "desktopwallpaper.h"
#include "htmlwallpaper.h"
#include "audiobeatdetector.h"
#include "songlibrary.h"
class SongAi;
class SystemMedia;
class MarqueeLabel;
class CoverLabel;
class TrackDelegate;
class QStackedWidget;
class LyricsOnlyView;
class MainWindow : public QMainWindow
{
    Q_OBJECT
public: explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
protected: void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
private slots: void onPlayPause();
    void onPrevious();
    void onNext();
    void onPlaylistDoubleClicked(const QModelIndex &idx);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus s);
    void onPlaybackStateChanged(QMediaPlayer::PlaybackState s);
    void onDurationChanged(qint64 d);
    void onPositionChanged(qint64 p);
    void onMediaErrorOccurred(QMediaPlayer::Error error, const QString &errorString);
    void onOpenSettings();
    void onMusicDirChanged(const QString &dir);
    void onLyricsDirChanged(const QString &dir);
    void onTogglePin();
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onPlaylistSwitchClicked();
    void onToggleFavorite(int trackRow);
    void onAddToPlaylist(const QString &playlistName, int trackRow);
    void onAddCoverImage();
private: void setupPlayer();
    void setupUI();
    void applyStyleSheet();
    void savePlaybackState();
    void restorePlaybackState();
    void loadDir(const QString &dir);
    void loadFiles(const QStringList &paths);
    void playTrack(int index);
    int nextTrackIndex() const;
    QString formatTime(qint64 ms) const;
    void updateTitleBarTitle(const QString &title);
    void editLyricsFile(int row);
    void openLyricsEditor(SongTrack song);
    void showPlaylistSwitchMenu();
    void showAddToPlaylistMenu(int trackRow, const QPoint &globalPos);
    void initWallpaperLyrics();
    void syncHtmlWallpaperTrack();
    void syncHtmlWallpaperPlayback();
    void setLyricsOnly(bool enabled);
    void updatePlayerChrome();
    struct LyricsTransport
    {
        qint64 duration;
        qreal rate;
        bool hasTimeline;
        bool localControls;
        bool canSeek;
        bool playing;
        bool advancing;

        bool operator==(const LyricsTransport &other) const;
    };
    void seekLocalPlayback(qint64 position);
    void resetLyricsSchedule();
    qint64 mediaPosition() const;
    void drawLyricFrame(bool force = false);
    void syncLyricsSchedule(const LyricsTransport &transport);
    void renderScheduledLyrics(qint64 position);
    qint64 scheduledLyricsPosition() const;
    void scheduleNextLyric();
    void onLyricBoundary();
    bool usesSystemMedia() const;
    SongTrack currentSong() const;
    void applySongWallpaper();
    void tryAiMatch(const SongTrack &song, const LyricMatch &match);
    QString aiMatchKey(const SongTrack &song, const LyricMatch &match) const;
    void updateHtmlWallpaperAudio(const QAudioBuffer &buffer);
    void resetHtmlWallpaperAudio();
private: QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audio = nullptr;
    QAudioBufferOutput *m_audioBufferOutput = nullptr;
    AudioBeatDetector m_audioBeatDetector;
    QElapsedTimer m_lastAudioMessage;
    float m_pendingBeatStrength = 0;
    Playlist *m_playlist = nullptr;
    int m_currentIndex = -1;
    bool m_seeking = false;
    enum PlayMode
    {
        Sequential, RepeatOne, Shuffle
    }
    ;
    PlayMode m_playMode = Sequential;
    QString m_currentPlaylistName = "全部音乐";
    QString m_musicDir;
    QString m_lyricsDir;
    bool m_showLyrics = false;
    PlaylistManager *m_plManager = nullptr;
    QWidget *m_bgCover = nullptr;
    QWidget *m_titleBar = nullptr;
    QLabel *m_lblWinTitle = nullptr;
    QPushButton *m_btnMin = nullptr;
    QPushButton *m_btnPin = nullptr;
    QPushButton *m_btnClose = nullptr;
    QPushButton *m_btnLyricsOnly = nullptr;
    QStackedWidget *m_mainPages = nullptr;
    LyricsOnlyView *m_lyricsView = nullptr;
    bool m_lyricsOnly = false;
    QTimer m_lyricsBoundaryTimer;
    QTimer m_lyricsFrameTimer;
    qreal m_clockScale = 1;
    qint64 m_lastWallpaperFrame = -1;
    QElapsedTimer m_lyricsClock;
    std::optional<LyricsTransport> m_lyricsTransport;
    qint64 m_lyricsClockPosition = 0;
    qint64 m_renderedLyricPosition = 0;
    qint64 m_nextLyricCheck = 0;
    int m_displayedLyricLine = -1;
    bool m_alwaysOnTop = false;
    QTimer *m_autoSaveTimer = nullptr;
    bool m_dragging = false;
    QPoint m_dragOffset;
    CoverLabel *m_lblCover = nullptr;
    MarqueeLabel *m_lblTitle = nullptr;
    QLabel *m_lblArtist = nullptr;
    QLabel *m_lblTimeElapsed = nullptr;
    QLabel *m_lblTimeTotal = nullptr;
    QSlider *m_seekBar = nullptr;
    QPushButton *m_btnPrev = nullptr;
    QPushButton *m_btnPlayPause = nullptr;
    QPushButton *m_btnNext = nullptr;
    QListView *m_listView = nullptr;
    TrackDelegate *m_trackDelegate = nullptr;
    QLabel *m_lblStatus = nullptr;
    QPushButton *m_btnSettings = nullptr;
    QPushButton *m_btnShuffle = nullptr;
    QPushButton *m_btnPlaylistSwitch = nullptr;
    QPushButton *m_btnAddCover = nullptr;
    LyricsOverlay *m_lyricsOverlay = nullptr;
    SettingsDialog *m_settingsDlg = nullptr;
    MiniControlWindow *m_miniControl = nullptr;
    bool m_enableMiniControl = false;
    QSystemTrayIcon *m_trayIcon = nullptr;
    QMenu *m_trayMenu = nullptr;
    bool m_minimizeToTray = false;
    DesktopWallpaperLyrics *m_wallpaperLyrics = nullptr;
    HtmlWallpaper *m_htmlWallpaper = nullptr;
    SystemMedia *m_systemMedia = nullptr;
    SongLibrary *m_songLibrary = nullptr;
    SongAi *m_songAi = nullptr;
    SongTrack m_activeSong;
    QString m_activeMediaSource;
    QString m_activeLyricPath;
    LyricTiming m_activeLyricTiming;
    QString m_defaultWallpaper;
    QString m_failedWallpaperPath;
    QSet<QString> m_aiRequests;
    QHash<QString, QString> m_aiErrors;
    bool m_enableSongWallpaper = false;
    bool m_externalPlayback = false;
}
;
