#pragma once

#include <qdbusabstractadaptor.h>
#include <qdbusextratypes.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qstringlist.h>
#include <qvariant.h>

class QQmlEngine;
class QJSEngine;

namespace nest::core {

class MprisController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY stateChanged)
    Q_PROPERTY(QString playbackStatus READ playbackStatus WRITE setPlaybackStatus NOTIFY stateChanged)
    Q_PROPERTY(QString loopStatus READ loopStatus WRITE setLoopStatus NOTIFY stateChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY stateChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs WRITE setPositionMs NOTIFY positionMsChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs WRITE setDurationMs NOTIFY stateChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext WRITE setCanGoNext NOTIFY stateChanged)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious WRITE setCanGoPrevious NOTIFY stateChanged)
    Q_PROPERTY(bool canSeek READ canSeek WRITE setCanSeek NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY stateChanged)
    Q_PROPERTY(QString artist READ artist WRITE setArtist NOTIFY stateChanged)
    Q_PROPERTY(QString album READ album WRITE setAlbum NOTIFY stateChanged)
    Q_PROPERTY(QString mediaUrl READ mediaUrl WRITE setMediaUrl NOTIFY stateChanged)

public:
    static MprisController* instance();
    static MprisController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    Q_INVOKABLE void updateTrack(const QString& path, const QString& title, const QString& artist,
        const QString& album, qint64 durationMs, bool playing, bool canNext, bool canPrev, bool canSeek);
    Q_INVOKABLE void notifySeeked(qint64 positionMs);

    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool v);

    [[nodiscard]] QString playbackStatus() const { return m_playbackStatus; }
    void setPlaybackStatus(const QString& status);

    [[nodiscard]] QString loopStatus() const { return m_loopStatus; }
    void setLoopStatus(const QString& loop);

    [[nodiscard]] bool shuffle() const { return m_shuffle; }
    void setShuffle(bool v);

    [[nodiscard]] double volume() const { return m_volume; }
    void setVolume(double v);

    [[nodiscard]] qint64 positionMs() const { return m_positionMs; }
    void setPositionMs(qint64 ms);

    [[nodiscard]] qint64 durationMs() const { return m_durationMs; }
    void setDurationMs(qint64 ms);

    [[nodiscard]] bool canGoNext() const { return m_canGoNext; }
    void setCanGoNext(bool v);

    [[nodiscard]] bool canGoPrevious() const { return m_canGoPrevious; }
    void setCanGoPrevious(bool v);

    [[nodiscard]] bool canSeek() const { return m_canSeek; }
    void setCanSeek(bool v);

    [[nodiscard]] QString title() const { return m_title; }
    void setTitle(const QString& t);

    [[nodiscard]] QString artist() const { return m_artist; }
    void setArtist(const QString& a);

    [[nodiscard]] QString album() const { return m_album; }
    void setAlbum(const QString& a);

    [[nodiscard]] QString mediaUrl() const { return m_mediaUrl; }
    void setMediaUrl(const QString& url);

    [[nodiscard]] QVariantMap buildMetadata() const;
    [[nodiscard]] QDBusObjectPath trackObjectPath() const { return m_trackPath; }

signals:
    void stateChanged();
    void positionMsChanged();

    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void seekRelativeMsRequested(qint64 deltaMs);
    void setPositionMsRequested(qint64 posMs);
    void shuffleChangedFromRemote(bool shuffle);
    void loopStatusChangedFromRemote(const QString& loopStatus);
    void volumeChangedFromRemote(double volume);
    void raiseRequested();

private:
    explicit MprisController(QObject* parent = nullptr);

    void registerService();
    void unregisterService();
    void emitPropertiesChanged(const QVariantMap& changedProps);
    void refreshArtFile(const QString& localPath);

    bool m_registered = false;
    bool m_active = false;
    QString m_playbackStatus = QStringLiteral("Stopped");
    QString m_loopStatus = QStringLiteral("None");
    bool m_shuffle = false;
    double m_volume = 1.0;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    bool m_canGoNext = false;
    bool m_canGoPrevious = false;
    bool m_canSeek = false;
    QString m_title;
    QString m_artist;
    QString m_album;
    QString m_mediaUrl;
    QString m_artUrl;
    int m_trackCounter = 1;
    QDBusObjectPath m_trackPath{ QStringLiteral("/dev/nest/track/0") };
    QString m_serviceName;
};

} // namespace nest::core
