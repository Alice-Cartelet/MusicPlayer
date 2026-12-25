#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QObject>
#include "lrcxparser.h"

struct SongTrack
{
    QString title;
    QString artist;
    QString album;
    QString filePath;
    qint64 duration = 0;

    bool isValid() const { return !title.trimmed().isEmpty(); }
    QString key() const;
    QString label() const;
};

struct LyricCandidate
{
    QString path;
    QString title;
    QString artist;
    QString stem;
    QString titleKey;
    QString artistKey;
    QString stemKey;
    qint64 duration = 0;
};

struct LyricFileName
{
    QString name;
    QList<LyricCandidate> files;
};

struct LyricMatch
{
    QString path;
    QString status;
    QList<LyricFileName> catalog;
    QString signature;
    bool checked = false;
};

class SongLibrary : public QObject
{
    Q_OBJECT
public:
    explicit SongLibrary(QObject *parent = nullptr);
    void setDirectories(const QString &lyrics, const QString &music);
    void refresh(bool force = false);
    LyricMatch match(const SongTrack &song) const;
    static QString resolveLyricFile(const SongTrack &song, const LyricFileName &entry);
    bool setLyricMatch(const SongTrack &song, const QString &path, const QString &signature = {});
    bool clearLyricMatch(const SongTrack &song);
    LyricTiming lyricTiming(const SongTrack &song, const QString &lyrics) const;
    bool setLyricTiming(const SongTrack &song, const QString &lyrics, LyricTiming timing);
    QString wallpaper(const SongTrack &song, const QString &lyricPath = {}) const;
    QJsonObject wallpapers() const { return m_wallpapers; }
    bool setWallpaper(const SongTrack &song, const QString &lyricPath, const QString &path);
    bool removeWallpapers(const QStringList &keys);
    static bool usableFile(const QString &path, const QStringList &extensions);

signals:
    void lyricsChanged();
    void wallpapersChanged();

private:
    struct Index
    {
        QList<LyricCandidate> preferred;
        QList<LyricFileName> catalog;
        QString signature;
        QStringList directories;
    };
    static Index scan(const QStringList &directories);
    bool save(const QJsonObject &matches, const QJsonObject &wallpapers, const QJsonObject &timing) const;
    QString wallpaperKey(const SongTrack &song, const QString &lyricPath) const;
    void watchDirs(const QStringList &directories);

    QString m_dataPath;
    QString m_lyricsDirectory;
    QStringList m_directories;
    QElapsedTimer m_scanAge;
    QFutureWatcher<Index> m_scan;
    QFileSystemWatcher m_directoryWatcher;
    Index m_index;
    QJsonObject m_matches;
    QJsonObject m_wallpapers;
    QJsonObject m_timing;
    bool m_rescan = false;
};
