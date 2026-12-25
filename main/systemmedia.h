#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include "songlibrary.h"

class SystemMedia : public QObject
{
    Q_OBJECT
public:
    explicit SystemMedia(QObject *parent = nullptr);
    ~SystemMedia() override;
    void setEnabled(bool enabled);
    SongTrack song() const { return m_song; }
    const QImage &cover() const { return m_cover; }
    QString source() const { return m_source; }
    QString state() const { return m_state; }
    QString status() const { return m_status; }
    bool hasTimeline() const { return m_hasTimeline; }
    qreal playbackRate() const { return m_rate; }
    qint64 position() const;

signals:
    void changed();
    void coverChanged();

private:
    void readOutput();
    void applyState(const QJsonObject &payload);
    void applyCover(const QJsonObject &payload);
    void start();
    void reset(const QString &status);

    QProcess m_process;
    QTimer m_restart;
    QTimer m_startupTimeout;
    QTimer m_unavailableTimeout;
    QByteArray m_buffer;
    SongTrack m_song;
    QImage m_cover;
    QString m_source;
    QString m_state;
    QString m_status;
    QElapsedTimer m_positionClock;
    qint64 m_position = 0;
    double m_rate = 1;
    bool m_hasTimeline = false;
    bool m_enabled = false;
};
