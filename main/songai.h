#pragma once

#include "songlibrary.h"
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <functional>

class SongAi : public QObject
{
    Q_OBJECT
public:
    struct Options
    {
        QString provider;
        QString model;
        QString apiKey;
    };

    explicit SongAi(QObject *parent = nullptr);
    static Options savedOptions();
    static QString defaultModel(const QString &provider);
    static QString storedKey(const QString &provider);
    static bool saveKey(const QString &provider, const QString &key);
    static bool automaticMatching();
    QString lastLyricUsage() const { return m_lastLyricUsage; }

    void test(const Options &options, QObject *context, std::function<void(QString)> result);
    void match(const Options &options, const SongTrack &song, const QList<LyricFileName> &catalog,
               QObject *context, std::function<void(int, QString)> result);
    void generate(const Options &options, const SongTrack &song, const QString &style, bool useMeme,
                  QObject *context, std::function<void(QString, QString)> result);

signals:
    void lyricUsageChanged(const QString &usage);

private:
    using Result = std::function<void(QJsonObject, QString, QJsonObject)>;
    void request(const Options &options, const QString &instruction, const QJsonObject &input,
                 int tokens, QObject *context, Result result, const QJsonArray &catalog = {});
    void updateLyricUsage(qsizetype count, const QJsonObject &usage);
    QString writeWallpaper(const SongTrack &song, const QJsonObject &design) const;

    QNetworkAccessManager *m_network;
    QString m_generatedDirectory;
    QString m_lastLyricUsage;
};
