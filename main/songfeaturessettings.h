#pragma once

#include "songai.h"
#include <QHash>

class QCheckBox;
class QComboBox;
class QDialog;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QVBoxLayout;

class SongFeaturesSettings : public QObject
{
    Q_OBJECT
public:
    SongFeaturesSettings(SongLibrary *library, SongAi *ai, QDialog *dialog,
                         QVBoxLayout *systemPage, QVBoxLayout *htmlPage, QVBoxLayout *aiPage,
                         QVBoxLayout *generationPage);
    void load();
    bool save();
    void setCurrent(const SongTrack &song, const QString &lyrics, const QString &matchStatus,
                    const QString &systemStatus);
    void setPlaylist(const QList<SongTrack> &songs);
    void chooseLyricFile(SongTrack song, const QString &currentLyrics, QWidget *parent);

signals:
    void saved(bool systemEnabled);
    void rematchRequested();

private:
    void changeProvider();
    SongAi::Options options() const;
    void refreshWallpapers();
    void pickBatch();
    void generate(const QList<SongTrack> &songs);
    void generateNext();
    void updateGenerationControls();
    void applySelected();
    void showError(const QString &message);

    SongLibrary *m_library;
    SongAi *m_ai;
    QDialog *m_dialog;
    SongTrack m_current;
    QString m_lyrics;
    QList<SongTrack> m_playlist;
    QHash<QString, SongAi::Options> m_drafts;
    QString m_loadedProvider;
    QCheckBox *m_systemEnabled;
    QLabel *m_systemStatus;
    QLabel *m_songStatus;
    QLabel *m_lyricStatus;
    QPushButton *m_chooseLyric;
    QPushButton *m_rematch;
    QLabel *m_wallpaperStatus;
    QPushButton *m_bindWallpaper;
    QListWidget *m_wallpapers;
    QPushButton *m_removeWallpaper;
    QComboBox *m_provider;
    QLineEdit *m_model;
    QLineEdit *m_key;
    QPushButton *m_showKey;
    QCheckBox *m_autoMatch;
    QLabel *m_apiStatus;
    QComboBox *m_style;
    QCheckBox *m_useMeme;
    QListWidget *m_results;
    QLabel *m_generationStatus;
    QPushButton *m_generateOne;
    QPushButton *m_generateBatch;
    QPushButton *m_cancelGeneration;
    QPushButton *m_preview;
    QPushButton *m_apply;
    QList<SongTrack> m_queue;
    QList<SongTrack> m_resultSongs;
    SongAi::Options m_generationOptions;
    QString m_generationStyle;
    bool m_generationUsesMeme = false;
    qsizetype m_generationIndex = 0;
    quint64 m_generationId = 0;
    bool m_generating = false;
};
