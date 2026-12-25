#include "songlibrary.h"
#include "lrcxparser.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QtConcurrentRun>
#include <algorithm>
#include <limits>
#include <utility>

namespace {
const QStringList lyricExtensions{"lrc", "lrcx"};
const QStringList htmlExtensions{"htm", "html"};

QString normalized(const QString &value)
{
    static const QRegularExpression separators("[^\\p{L}\\p{M}\\p{N}]",
                                                QRegularExpression::UseUnicodePropertiesOption);
    return QString(value.normalized(QString::NormalizationForm_KC).toCaseFolded()).remove(separators);
}

QString digest(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString baseName(const QFileInfo &file)
{
    static const QRegularExpression audioSuffix(
        R"(\s*(?:-\s*)?$)");
    static const QRegularExpression extension(
        R"(\.(?:mp3|flac|m4a|aac|ogg|wav|wma|opus|ape|qmcflac|qmc0)$)",
        QRegularExpression::CaseInsensitiveOption);
    return QString(file.completeBaseName()).remove(audioSuffix).remove(extension).trimmed();
}

int similarity(const QString &a, const QString &b)
{
    if (a.isEmpty() || b.isEmpty()) return 0;
    if (a == b) return 100;
    const qsizetype shorter = qMin(a.size(), b.size());
    const qsizetype longer = qMax(a.size(), b.size());
    if (shorter >= 3 && (a.contains(b) || b.contains(a)))
        return 45 + int(45 * shorter / longer);
    if (shorter < 3 || shorter * 3 < longer) return 0;
    QString available = b;
    int common = 0;
    for (qsizetype i = 0; i + 1 < a.size(); ++i) {
        const auto index = available.indexOf(QStringView(a).sliced(i, 2));
        if (index >= 0) {
            ++common;
            available[index] = QChar();
        }
    }
    return int(200 * common / (a.size() + b.size() - 2));
}

QString matchKey(const SongTrack &song)
{
    if (!song.filePath.isEmpty())
        return digest(QDir::cleanPath(QFileInfo(song.filePath).absoluteFilePath()).toUtf8());
    return song.key();
}

QString timingKey(const SongTrack &song, const QString &lyrics)
{
    return song.key() + '-' + digest(QFileInfo(lyrics).canonicalFilePath().toUtf8());
}

bool compatible(const QJsonObject &entry, const SongTrack &song)
{
    const qint64 known = entry.value("duration").toInteger();
    return known <= 0 || song.duration <= 0 || qAbs(known - song.duration) <= 8000;
}

QJsonArray variants(const QJsonValue &value)
{
    if (value.isObject()) return QJsonArray{value};
    return value.toArray();
}

QJsonObject bestVariant(const QJsonArray &entries, const SongTrack &song)
{
    QJsonObject best;
    qint64 nearest = std::numeric_limits<qint64>::max();
    for (const auto &value : entries) {
        const auto entry = value.toObject();
        if (!compatible(entry, song)) continue;
        const qint64 duration = entry.value("duration").toInteger();
        if (song.duration <= 0 && duration > 0 && entries.size() > 1) continue;
        const qint64 difference = song.duration <= 0 || duration <= 0 ? 9000 : qAbs(song.duration - duration);
        if (difference < nearest) {
            nearest = difference;
            best = entry;
        }
    }
    return best;
}

void insertVariant(QJsonObject &records, const QString &key, const SongTrack &song, const QJsonObject &entry)
{
    auto entries = variants(records.value(key));
    const auto previous = bestVariant(entries, song);
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (entries.at(i).toObject() == previous) {
            entries.removeAt(i);
            break;
        }
    }
    entries.append(entry);
    records.insert(key, entries);
}

void removeVariant(QJsonObject &records, const QString &key, const SongTrack &song)
{
    auto entries = variants(records.value(key));
    const auto previous = bestVariant(entries, song);
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (entries.at(i).toObject() == previous) {
            entries.removeAt(i);
            break;
        }
    }
    if (entries.isEmpty()) records.remove(key);
    else records.insert(key, entries);
}
}

QString SongTrack::key() const
{
    return digest(QJsonDocument(QJsonArray{normalized(title), normalized(artist)}).toJson(QJsonDocument::Compact));
}

QString SongTrack::label() const
{
    return artist.isEmpty() ? title : QString("%1 · %2").arg(title, artist);
}

SongLibrary::SongLibrary(QObject *parent)
    : QObject(parent),
      m_dataPath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/song-links.json")
{
    QFile data(m_dataPath);
    if (data.open(QIODevice::ReadOnly)) {
        const auto saved = QJsonDocument::fromJson(data.readAll()).object();
        m_matches = saved.value("lyrics").toObject();
        m_wallpapers = saved.value("wallpapers").toObject();
        m_timing = saved.value("timing").toObject();
    }
    connect(&m_directoryWatcher, &QFileSystemWatcher::directoryChanged, this, [this] { refresh(true); });
    connect(&m_scan, &QFutureWatcherBase::finished, this, [this] {
        if (m_rescan) {
            m_rescan = false;
            refresh(true);
            return;
        }
        m_index = m_scan.result();
        watchDirs(m_index.directories);
        emit lyricsChanged();
    });
}

void SongLibrary::setDirectories(const QString &lyrics, const QString &music)
{
    m_lyricsDirectory = lyrics;
    QStringList directories;
    for (const auto &path : {lyrics, music}) {
        if (!path.isEmpty() && QFileInfo(path).isDir())
            directories.append(QDir(path).absolutePath());
    }
    directories.removeDuplicates();
    if (directories == m_directories) return;
    m_directories = directories;
    m_index = {};
    watchDirs(m_directories);
    refresh(true);
}

void SongLibrary::watchDirs(const QStringList &directories)
{
    const auto watching = m_directoryWatcher.directories();
    const QSet<QString> current(watching.cbegin(), watching.cend());
    const QSet<QString> desired(directories.cbegin(), directories.cend());
    const auto removed = (current - desired).values();
    const auto added = (desired - current).values();
    if (!removed.isEmpty()) m_directoryWatcher.removePaths(removed);
    if (!added.isEmpty()) m_directoryWatcher.addPaths(added);
}

void SongLibrary::refresh(bool force)
{
    if (m_scan.isRunning()) {
        if (force) m_rescan = true;
        return;
    }
    if (!force && m_scanAge.isValid() && m_scanAge.elapsed() < 60000) return;
    m_scanAge.restart();
    const auto dirs = m_directories;
    m_scan.setFuture(QtConcurrent::run([dirs] { return scan(dirs); }));
}

bool SongLibrary::usableFile(const QString &path, const QStringList &extensions)
{
    const QFileInfo file(path);
    return file.isFile() && file.isReadable() && extensions.contains(file.suffix().toLower());
}

SongLibrary::Index SongLibrary::scan(const QStringList &directories)
{
    static const QRegularExpression tag(R"(^\[(ti|ar|length):([^\]\r\n]*)\])",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    static const QRegularExpression time(R"(^(\d{1,3}):(\d{1,2})(?:\.\d+)?$)");
    QHash<QString, LyricCandidate> files;
    QMap<QString, QList<LyricCandidate>> catalog;
    QSet<QString> visited;
    QSet<QString> folders;
    for (const auto &dir : directories) {
        folders.insert(dir);
        QDirIterator iterator(dir, QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::Readable,
                              QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QFileInfo file(iterator.next());
            if (file.isDir()) {
                if (!file.isSymLink()) folders.insert(file.absoluteFilePath());
                continue;
            }
            if (!lyricExtensions.contains(file.suffix().toLower())) continue;
            const QString path = file.canonicalFilePath();
            if (path.isEmpty() || visited.contains(path)) continue;
            visited.insert(path);
            LyricCandidate lyric;
            lyric.path = path;
            lyric.stem = baseName(file);
            lyric.stemKey = normalized(lyric.stem);
            QFile content(path);
            if (content.open(QIODevice::ReadOnly)) {
                const QByteArray bytes = content.read(16384);
                QStringDecoder decode(QStringDecoder::encodingForData(bytes).value_or(QStringDecoder::Utf8));
                QString head = decode(bytes);
                if (decode.hasError()) head = QString::fromLocal8Bit(bytes);
                auto tags = tag.globalMatch(head);
                while (tags.hasNext()) {
                    const auto field = tags.next();
                    const QString name = field.captured(1).toLower();
                    const QString value = field.captured(2).trimmed().left(180);
                    if (name == "ti" && lyric.title.isEmpty()) lyric.title = value;
                    if (name == "ar" && lyric.artist.isEmpty()) lyric.artist = value;
                    if (name == "length") {
                        const auto length = time.match(value);
                        if (length.hasMatch())
                            lyric.duration = (length.captured(1).toLongLong() * 60 + length.captured(2).toLongLong()) * 1000;
                    }
                }
            }
            lyric.titleKey = normalized(lyric.title);
            lyric.artistKey = normalized(lyric.artist);
            const QString group = file.absolutePath() + '/' + lyric.stem.toCaseFolded();
            if (!files.contains(group) || file.suffix().compare("lrcx", Qt::CaseInsensitive) == 0)
                files.insert(group, lyric);
            catalog[file.fileName()].append(lyric);
        }
    }
    Index index;
    index.directories = folders.values();
    index.preferred = files.values();
    QJsonArray signature;
    for (auto entry = catalog.begin(); entry != catalog.end(); ++entry) {
        auto &sameNames = entry.value();
        std::sort(sameNames.begin(), sameNames.end(), [](const LyricCandidate &a, const LyricCandidate &b) {
            return a.path < b.path;
        });
        for (const auto &lyric : std::as_const(sameNames))
            signature.append(QJsonArray{lyric.path, lyric.titleKey, lyric.artistKey, lyric.duration});
        index.catalog.append({entry.key(), sameNames});
    }
    index.signature = "catalog-v1:" + digest(QJsonDocument(signature).toJson(QJsonDocument::Compact));
    return index;
}

LyricMatch SongLibrary::match(const SongTrack &song) const
{
    LyricMatch match;
    if (!song.isValid()) return match;
    const auto entries = variants(m_matches.value(matchKey(song)));
    auto cached = song.filePath.isEmpty() || entries.isEmpty() ? bestVariant(entries, song) : entries.last().toObject();
    const auto shared = bestVariant(variants(m_matches.value(song.key())), song);
    for (const auto &entry : {cached, shared}) {
        const QString manual = entry.value("path").toString();
        if (manual.isEmpty() || !entry.value("signature").toString().isEmpty()) continue;
        if (usableFile(manual, lyricExtensions)) {
            match.path = manual;
            match.status = tr("手动匹配");
        } else {
            match.checked = true;
            match.status = tr("手动绑定的歌词文件不可用，请重新选择");
        }
        return match;
    }
    if (!song.filePath.isEmpty()) {
        const QString nearby = LrcxParser::findLyricFile(song.filePath, m_lyricsDirectory);
        if (usableFile(nearby, lyricExtensions)) {
            match.path = nearby;
            match.status = tr("本地同名歌词");
            return match;
        }
        if (cached.isEmpty()) cached = shared;
    }
    const QString savedPath = cached.value("path").toString();
    if (usableFile(savedPath, lyricExtensions)) {
        match.path = savedPath;
        match.status = cached.value("signature").toString().isEmpty() ? tr("手动匹配") : tr("已缓存的 AI 匹配");
        return match;
    }

    struct Ranked { const LyricCandidate *lyric; int score; bool exact; };
    QList<Ranked> ranked;
    const QString title = normalized(song.title.left(180));
    const QString artist = normalized(song.artist.left(180));
    const QString fileName = normalized(QFileInfo(song.filePath).completeBaseName());
    for (const auto &lyric : m_index.preferred) {
        const bool sameArtist = !artist.isEmpty() && artist == lyric.artistKey;
        const bool differentArtist = !artist.isEmpty() && !lyric.artistKey.isEmpty() && !sameArtist;
        const bool exactTitle = !title.isEmpty() && (title == lyric.titleKey || title == lyric.stemKey ||
            (!artist.isEmpty() && (artist + title == lyric.stemKey || title + artist == lyric.stemKey)));
        const bool exactName = !fileName.isEmpty() && fileName == lyric.stemKey;
        const bool knownDuration = song.duration > 0 && lyric.duration > 0;
        const bool nearDuration = knownDuration && qAbs(song.duration - lyric.duration) <= 5000;
        const bool differentDuration = knownDuration && qAbs(song.duration - lyric.duration) > 12000;
        int score = exactTitle || exactName ? 100 : qMax(similarity(title, lyric.titleKey), similarity(title, lyric.stemKey));
        if (score < 35 && !sameArtist) continue;
        score += sameArtist ? 24 : differentArtist ? -28 : 0;
        score += nearDuration ? 10 : differentDuration ? -20 : 0;
        if (!usableFile(lyric.path, lyricExtensions)) continue;
        ranked.append({&lyric, score, (exactTitle || exactName) && !differentArtist && !differentDuration});
    }
    std::sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        if (a.score != b.score) return a.score > b.score;
        return a.lyric->path < b.lyric->path;
    });
    if (!ranked.isEmpty() && ranked.front().exact &&
        (ranked.size() == 1 || ranked.front().score - ranked[1].score >= 12)) {
        match.path = ranked.front().lyric->path;
        match.status = tr("本地歌词已匹配");
        return match;
    }

    match.signature = m_index.signature;
    if (m_scan.isRunning() || m_rescan) {
        match.status = tr("正在索引本地歌词…");
        return match;
    }
    match.catalog = m_index.catalog;
    match.checked = cached.contains("path") && savedPath.isEmpty() && compatible(cached, song) &&
        cached.value("signature").toString() == match.signature;
    match.status = match.checked ? tr("AI 已检查，无合适歌词") :
        match.catalog.isEmpty() ? tr("未找到本地歌词") : tr("歌词匹配待确认");
    return match;
}

QString SongLibrary::resolveLyricFile(const SongTrack &song, const LyricFileName &entry)
{
    QString path;
    int bestScore = std::numeric_limits<int>::min();
    const QString artist = normalized(song.artist);
    const QString title = normalized(song.title);
    for (const auto &file : entry.files) {
        if (!usableFile(file.path, lyricExtensions)) continue;
        int score = file.titleKey == title ? 12 : 0;
        if (!artist.isEmpty() && !file.artistKey.isEmpty()) score += file.artistKey == artist ? 30 : -30;
        if (song.duration > 0 && file.duration > 0) {
            const auto difference = qAbs(song.duration - file.duration);
            if (difference <= 5000) score += 8;
            else if (difference > 12000) score -= 12;
        }
        if (score > bestScore) {
            bestScore = score;
            path = file.path;
        } else if (score == bestScore) {
            path.clear();
        }
    }
    return path;
}
bool SongLibrary::setLyricMatch(const SongTrack &song, const QString &path, const QString &signature)
{
    if (!song.isValid() || (!path.isEmpty() && !usableFile(path, lyricExtensions))) return false;
    auto matches = m_matches;
    const QJsonObject entry{{"path", path}, {"signature", signature}, {"duration", song.duration}};
    insertVariant(matches, song.key(), song, entry);
    if (!song.filePath.isEmpty()) matches.insert(matchKey(song), QJsonArray{entry});
    if (!save(matches, m_wallpapers, m_timing)) return false;
    m_matches = matches;
    emit lyricsChanged();
    return true;
}

bool SongLibrary::clearLyricMatch(const SongTrack &song)
{
    auto matches = m_matches;
    removeVariant(matches, song.key(), song);
    if (!song.filePath.isEmpty()) matches.remove(matchKey(song));
    if (!save(matches, m_wallpapers, m_timing)) return false;
    m_matches = matches;
    emit lyricsChanged();
    return true;
}

LyricTiming SongLibrary::lyricTiming(const SongTrack &song, const QString &lyrics) const
{
    if (!song.isValid() || lyrics.isEmpty()) return {};
    const auto timing = m_timing.value(timingKey(song, lyrics)).toObject();
    return {qBound(-30000, timing.value("advanceMs").toInt(), 30000),
            qBound(50, timing.value("speedPercent").toInt(100), 200)};
}

bool SongLibrary::setLyricTiming(const SongTrack &song, const QString &lyrics, LyricTiming timing)
{
    if (!song.isValid() || !usableFile(lyrics, lyricExtensions)) return false;
    timing.advanceMs = qBound(-30000, timing.advanceMs, 30000);
    timing.speedPercent = qBound(50, timing.speedPercent, 200);
    if (lyricTiming(song, lyrics) == timing) return true;
    auto timings = m_timing;
    const QString key = timingKey(song, lyrics);
    if (timing == LyricTiming{}) timings.remove(key);
    else timings.insert(key, QJsonObject{{"advanceMs", timing.advanceMs}, {"speedPercent", timing.speedPercent}});
    if (!save(m_matches, m_wallpapers, timings)) return false;
    m_timing = timings;
    emit lyricsChanged();
    return true;
}

QString SongLibrary::wallpaperKey(const SongTrack &song, const QString &lyricPath) const
{
    if (!lyricPath.isEmpty()) {
        const QFileInfo file(lyricPath);
        return "lyric-" + digest((file.absolutePath() + '/' + baseName(file).toCaseFolded()).toUtf8());
    }
    return song.filePath.isEmpty() ? song.key() : "file-" + matchKey(song);
}

QString SongLibrary::wallpaper(const SongTrack &song, const QString &lyricPath) const
{
    if (!song.isValid()) return {};
    for (const auto &key : {wallpaperKey(song, lyricPath), wallpaperKey(song, {}), song.key()}) {
        const auto item = m_wallpapers.value(key).toObject();
        const QString path = item.value("path").toString();
        if ((key != song.key() || compatible(item, song)) && usableFile(path, htmlExtensions)) return path;
    }
    QJsonArray aliases;
    for (const auto &value : m_wallpapers) {
        const auto item = value.toObject();
        if (item.value("song").toString() == song.key() && usableFile(item.value("path").toString(), htmlExtensions))
            aliases.append(item);
    }
    const auto alias = bestVariant(aliases, song);
    if (aliases.size() > 1 && song.duration <= 0) return {};
    if (!alias.isEmpty()) {
        const auto duration = alias.value("duration").toInteger();
        int matches = 0;
        for (const auto &value : aliases) {
            if (value.toObject().value("duration").toInteger() == duration && ++matches > 1) return {};
        }
    }
    return alias.value("path").toString();
}

bool SongLibrary::setWallpaper(const SongTrack &song, const QString &lyricPath, const QString &path)
{
    if (!song.isValid() || !usableFile(path, htmlExtensions)) return false;
    auto wallpapers = m_wallpapers;
    QString key = wallpaperKey(song, lyricPath);
    if (key == song.key() && song.duration > 0) {
        QString existing;
        qint64 nearest = 8001;
        for (auto it = wallpapers.begin(); it != wallpapers.end(); ++it) {
            if (!it.key().startsWith(key + '-')) continue;
            const qint64 difference = qAbs(it.value().toObject().value("duration").toInteger() - song.duration);
            if (difference >= nearest) continue;
            nearest = difference;
            existing = it.key();
        }
        key = existing.isEmpty() ? key + '-' + QString::number(song.duration) : existing;
    }
    wallpapers.insert(key, QJsonObject{{"label", song.label()}, {"path", path}, {"duration", song.duration}, {"song", song.key()}});
    if (!save(m_matches, wallpapers, m_timing)) return false;
    m_wallpapers = wallpapers;
    emit wallpapersChanged();
    return true;
}

bool SongLibrary::removeWallpapers(const QStringList &keys)
{
    auto wallpapers = m_wallpapers;
    for (const auto &key : keys) wallpapers.remove(key);
    if (!save(m_matches, wallpapers, m_timing)) return false;
    m_wallpapers = wallpapers;
    emit wallpapersChanged();
    return true;
}

bool SongLibrary::save(const QJsonObject &matches, const QJsonObject &wallpapers, const QJsonObject &timing) const
{
    if (!QDir().mkpath(QFileInfo(m_dataPath).absolutePath())) return false;
    QSaveFile file(m_dataPath);
    const QByteArray data = QJsonDocument(QJsonObject{{"lyrics", matches}, {"wallpapers", wallpapers}, {"timing", timing}}).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
