#include "systemmedia.h"

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

SystemMedia::SystemMedia(QObject *parent) : QObject(parent)
{
    m_restart.setSingleShot(true);
    m_restart.setInterval(5000);
    m_startupTimeout.setSingleShot(true);
    m_startupTimeout.setInterval(12000);
    m_unavailableTimeout.setSingleShot(true);
    m_unavailableTimeout.setInterval(3500);
    connect(&m_restart, &QTimer::timeout, this, &SystemMedia::start);
    connect(&m_startupTimeout, &QTimer::timeout, &m_process, &QProcess::kill);
    connect(&m_unavailableTimeout, &QTimer::timeout, this, [this] {
        reset(tr("暂时无法读取系统播放信息。"));
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &SystemMedia::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] { m_process.readAllStandardError(); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_enabled) {
            m_startupTimeout.stop();
            reset(tr("无法启动 Windows 媒体监听。"));
        }
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_startupTimeout.stop();
        if (!m_enabled) return;
        if (code != 1 || status == QProcess::CrashExit) {
            reset(tr("Windows 媒体监听暂不可用。"));
            m_restart.start();
        }
    });
#ifdef Q_OS_WIN
    m_process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif
}

SystemMedia::~SystemMedia()
{
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void SystemMedia::setEnabled(bool enabled)
{
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    if (enabled) {
        if (m_process.state() == QProcess::NotRunning) start();
        else m_restart.start();
        return;
    }
    m_restart.stop();
    m_startupTimeout.stop();
    m_process.kill();
    reset(tr("系统播放检测已关闭。"));
}

void SystemMedia::start()
{
#ifdef Q_OS_WIN
    QFile script(":/system/systemmedia.ps1");
    if (!script.open(QIODevice::ReadOnly)) {
        reset(tr("系统媒体监听资源缺失。"));
        return;
    }
    const QString source = QString::fromUtf8(script.readAll());
    const QByteArray encoded(reinterpret_cast<const char *>(source.utf16()), source.size() * 2);
    m_buffer.clear();
    reset(tr("正在连接 Windows 媒体会话…"));
    m_startupTimeout.start();
    m_process.start(qEnvironmentVariable("SystemRoot", "C:/Windows") +
        "/System32/WindowsPowerShell/v1.0/powershell.exe",
        {"-NoLogo", "-NoProfile", "-NonInteractive", "-EncodedCommand", QString::fromLatin1(encoded.toBase64())});
#else
    reset(tr("系统播放检测需要 Windows 10 或更高版本。"));
#endif
}

void SystemMedia::reset(const QString &status)
{
    m_unavailableTimeout.stop();
    m_song = {};
    m_cover = {};
    m_source.clear();
    m_state.clear();
    m_hasTimeline = false;
    m_positionClock.invalidate();
    m_status = status;
    emit changed();
}

void SystemMedia::readOutput()
{
    constexpr qsizetype maxMessageBytes = 2 * 1024 * 1024;
    m_buffer += m_process.readAllStandardOutput();
    qsizetype newline;
    while ((newline = m_buffer.indexOf('\n')) >= 0) {
        const auto payload = newline <= maxMessageBytes ? QJsonDocument::fromJson(m_buffer.left(newline)).object() :
            QJsonObject();
        m_buffer.remove(0, newline + 1);
        if (!m_enabled) continue;
        if (payload.contains("cover")) applyCover(payload);
        else applyState(payload);
    }
    if (m_buffer.size() > maxMessageBytes) m_buffer.clear();
}

void SystemMedia::applyCover(const QJsonObject &payload)
{
    if (!m_song.isValid() || payload.value("source").toString() != m_source ||
        payload.value("title").toString().trimmed() != m_song.title ||
        payload.value("artist").toString() != m_song.artist || payload.value("album").toString() != m_song.album) return;
    const auto bytes = QByteArray::fromBase64(payload.value("cover").toString().toLatin1());
    if (bytes.isEmpty() || bytes.size() > 1024 * 1024) return;
    QBuffer stream;
    stream.setData(bytes);
    if (!stream.open(QIODevice::ReadOnly)) return;
    QImageReader reader(&stream);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    const auto format = reader.format();
    if (!size.isValid() || size.width() > 4096 || size.height() > 4096 ||
        !QList<QByteArray>{"jpeg", "png", "webp", "bmp", "gif", "ico"}.contains(format)) return;
    if (size.width() > 512 || size.height() > 512) reader.setScaledSize(size.scaled(512, 512, Qt::KeepAspectRatio));
    const auto image = reader.read();
    if (image.isNull()) return;
    m_cover = image;
    emit coverChanged();
}

void SystemMedia::applyState(const QJsonObject &payload)
{
    if (payload.value("failed").toBool()) {
        const QString error = payload.value("error").toString();
        reset(error.isEmpty() ? tr("此系统无法访问 Windows 媒体会话。") :
                                tr("此系统无法访问 Windows 媒体会话（%1）。").arg(error));
        return;
    }
    if (!payload.value("ready").toBool()) return;
    m_startupTimeout.stop();
    const QString title = payload.value("title").toString().trimmed();
    if (title.isEmpty()) {
        const bool unavailable = payload.value("unavailable").toBool();
        if (unavailable && m_song.isValid()) {
            if (!m_unavailableTimeout.isActive()) m_unavailableTimeout.start();
            return;
        }
        reset(unavailable ? tr("暂时无法读取系统播放信息。") : tr("等待支持 Windows 媒体控制的应用播放音乐。"));
        return;
    }
    m_unavailableTimeout.stop();
    const SongTrack song{title, payload.value("artist").toString(), payload.value("album").toString(),
                         {}, qMax<qint64>(0, payload.value("duration").toInteger())};
    const QString source = payload.value("source").toString();
    const QString state = payload.value("status").toString();
    const bool hasTimeline = payload.value("hasTimeline").toBool();
    const qreal rate = qBound(0.1, payload.value("rate").toDouble(1), 8.0);
    const bool identityChanged = m_song.title != song.title || m_song.artist != song.artist ||
        m_song.album != song.album || m_source != source;
    const bool songChanged = identityChanged || m_song.duration != song.duration ||
        m_state != state || m_hasTimeline != hasTimeline || m_rate != rate;
    if (identityChanged) m_cover = {};
    m_song = song;
    m_source = source;
    m_state = state;
    m_hasTimeline = hasTimeline;
    m_position = qMax<qint64>(0, payload.value("position").toInteger());
    m_rate = rate;
    const qint64 stamp = payload.value("stamp").toInteger();
    if (m_hasTimeline && m_state == "playing" && stamp > 0) {
        const qint64 age = QDateTime::currentMSecsSinceEpoch() - stamp;
        if (age > 0 && age < 24 * 60 * 60 * 1000) m_position += qint64(age * m_rate);
    }
    m_positionClock.restart();
    m_status = tr("%1 · %2").arg(m_source, m_hasTimeline ? tr("可同步歌词") : tr("当前应用未报告播放进度"));
    if (songChanged) emit changed();
}

qint64 SystemMedia::position() const
{
    if (!m_hasTimeline) return 0;
    const qint64 estimate = m_position + (m_state == "playing" && m_positionClock.isValid()
                                     ? qint64(m_positionClock.elapsed() * m_rate) : 0);
    return m_song.duration > 0 ? qMin(estimate, m_song.duration) : estimate;
}
