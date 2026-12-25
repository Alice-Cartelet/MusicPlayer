#pragma once

#include <QWidget>
#include <QPixmap>
#include <optional>
#include "lrcxparser.h"

class QComboBox;
class QImage;
class QJsonObject;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;

struct LyricsViewOptions
{
    int fontSize = 34;
    bool dark = false;
    bool surrounding = true;
    bool translation = true;
    bool useAi = false;

    static LyricsViewOptions load();
    void save() const;
};

class LyricsOnlyView : public QWidget
{
    Q_OBJECT
public:
    explicit LyricsOnlyView(QWidget *parent = nullptr);
    void applyOptions(LyricsViewOptions options);
    bool darkTheme() const { return m_options.dark; }
    bool allowsAiMatching() const { return m_options.useAi; }
    void setSong(const QString &song, const QString &lyricsPath, const QString &matchStatus, LyricTiming timing);
    void setCover(const QImage &cover);
    void invalidatePlayback() { m_lastUpdate.reset(); }
    void drawFrame(qint64 position, qint64 duration, const LrcLine *line, qint64 end);
    void updatePlayback(qint64 position, qint64 duration, bool hasTimeline, bool localControls,
                        bool canSeek, bool playing, qreal rate, const QJsonObject &line);

signals:
    void backdropChanged(const QPixmap &art);
    void settingsRequested();
    void searchLyricsRequested();
    void pickLyricsRequested();
    void previousRequested();
    void nextRequested();
    void playbackRequested();
    void seekRequested(qint64 position);
    void playbackRateRequested(qreal rate);
    void timingRequested(LyricTiming timing);

private:
    void paintEvent(QPaintEvent *) override;
    QPixmap m_backdrop;
    struct PlaybackUpdate
    {
        int lineIndex;
        qint64 duration;
        qint64 secondWithoutLyrics;
        qreal rate;
        bool hasTimeline;
        bool localControls;
        bool canSeek;
        bool playing;

        bool operator==(const PlaybackUpdate &other) const;
    };
    QLabel *m_cover;
    QLabel *m_title;
    QLabel *m_status;
    QLabel *m_previous;
    QLabel *m_current;
    QLabel *m_translation;
    QLabel *m_next;
    QLabel *m_elapsed;
    QLabel *m_duration;
    QLabel *m_source;
    QLabel *m_sourceText;
    QPushButton *m_searchLyrics;
    QPushButton *m_pickLyrics;
    QPushButton *m_play;
    QPushButton *m_prevTrack;
    QPushButton *m_nextTrack;
    QPushButton *m_settings;
    QPushButton *m_timingToggle;
    QComboBox *m_playbackRate;
    QSlider *m_progress;
    QWidget *m_timingPanel;
    QSpinBox *m_advance;
    QSpinBox *m_lyricSpeed;
    LyricsViewOptions m_options;
    std::optional<PlaybackUpdate> m_lastUpdate;
    QString m_lyricsPath;
    qint64 m_coverKey = 0;
    bool m_hasSong = false;
    bool m_hasLyrics = false;
};
