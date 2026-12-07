#include "mpriscontroller.hpp"

#include <qcoreapplication.h>
#include <qcryptographichash.h>
#include <qdbusconnection.h>
#include <qdbusmessage.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qimage.h>
#include <qjsengine.h>
#include <qqmlengine.h>
#include <qstandardpaths.h>
#include <qurl.h>

#ifdef NEST_HAS_TAGLIB
#include <attachedpictureframe.h>
#include <fileref.h>
#include <flacfile.h>
#include <flacpicture.h>
#include <id3v2tag.h>
#include <mpegfile.h>
#endif

namespace nest::core {

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")

    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRootAdaptor(MprisController* ctrl)
        : QDBusAbstractAdaptor(ctrl), m_ctrl(ctrl) {}

    [[nodiscard]] bool canQuit() const { return false; }
    [[nodiscard]] bool canRaise() const { return true; }
    [[nodiscard]] bool hasTrackList() const { return false; }
    [[nodiscard]] QString identity() const { return QStringLiteral("nest"); }
    [[nodiscard]] QString desktopEntry() const { return QStringLiteral("dev.nest.FileManager"); }
    [[nodiscard]] QStringList supportedUriSchemes() const { return { QStringLiteral("file") }; }
    [[nodiscard]] QStringList supportedMimeTypes() const {
        return {
            QStringLiteral("audio/mpeg"),
            QStringLiteral("audio/flac"),
            QStringLiteral("audio/ogg"),
            QStringLiteral("audio/wav"),
            QStringLiteral("audio/mp4"),
            QStringLiteral("video/mp4"),
            QStringLiteral("video/x-matroska"),
            QStringLiteral("video/webm"),
        };
    }

public slots:
    Q_NOREPLY void Raise() { emit m_ctrl->raiseRequested(); }
    Q_NOREPLY void Quit() {}

private:
    MprisController* m_ctrl;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")

    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)

public:
    explicit MprisPlayerAdaptor(MprisController* ctrl)
        : QDBusAbstractAdaptor(ctrl), m_ctrl(ctrl) {}

    [[nodiscard]] QString playbackStatus() const { return m_ctrl->playbackStatus(); }
    [[nodiscard]] QString loopStatus() const { return m_ctrl->loopStatus(); }
    void setLoopStatus(const QString& s) { emit m_ctrl->loopStatusChangedFromRemote(s); }
    [[nodiscard]] double rate() const { return 1.0; }
    void setRate(double) {}
    [[nodiscard]] bool shuffle() const { return m_ctrl->shuffle(); }
    void setShuffle(bool v) { emit m_ctrl->shuffleChangedFromRemote(v); }
    [[nodiscard]] QVariantMap metadata() const { return m_ctrl->buildMetadata(); }
    [[nodiscard]] double volume() const { return m_ctrl->volume(); }
    void setVolume(double v) { emit m_ctrl->volumeChangedFromRemote(std::clamp(v, 0.0, 1.0)); }
    [[nodiscard]] qlonglong position() const { return static_cast<qlonglong>(m_ctrl->positionMs()) * 1000LL; }
    [[nodiscard]] double minimumRate() const { return 1.0; }
    [[nodiscard]] double maximumRate() const { return 1.0; }
    [[nodiscard]] bool canGoNext() const { return m_ctrl->canGoNext(); }
    [[nodiscard]] bool canGoPrevious() const { return m_ctrl->canGoPrevious(); }
    [[nodiscard]] bool canPlay() const { return m_ctrl->active(); }
    [[nodiscard]] bool canPause() const { return m_ctrl->active(); }
    [[nodiscard]] bool canSeek() const { return m_ctrl->canSeek(); }
    [[nodiscard]] bool canControl() const { return true; }

public slots:
    Q_NOREPLY void Next() { emit m_ctrl->nextRequested(); }
    Q_NOREPLY void Previous() { emit m_ctrl->previousRequested(); }
    Q_NOREPLY void Pause() { emit m_ctrl->pauseRequested(); }
    Q_NOREPLY void PlayPause() { emit m_ctrl->playPauseRequested(); }
    Q_NOREPLY void Stop() { emit m_ctrl->stopRequested(); }
    Q_NOREPLY void Play() { emit m_ctrl->playRequested(); }
    Q_NOREPLY void Seek(qlonglong offsetUs) { emit m_ctrl->seekRelativeMsRequested(offsetUs / 1000LL); }
    Q_NOREPLY void SetPosition(const QDBusObjectPath& trackId, qlonglong positionUs) {
        if (trackId == m_ctrl->trackObjectPath() || trackId.path().isEmpty())
            emit m_ctrl->setPositionMsRequested(std::max<qint64>(0, positionUs / 1000LL));
    }
    Q_NOREPLY void OpenUri(const QString&) {}

signals:
    void Seeked(qlonglong Position);

private:
    MprisController* m_ctrl;
};

MprisController::MprisController(QObject* parent)
    : QObject(parent) {
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);
}

MprisController* MprisController::instance() {
    static MprisController s_inst;
    return &s_inst;
}

MprisController* MprisController::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    MprisController* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

void MprisController::registerService() {
    if (m_registered)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), this);

    QString svc = QStringLiteral("org.mpris.MediaPlayer2.nest");
    if (!bus.registerService(svc)) {
        svc = QStringLiteral("org.mpris.MediaPlayer2.nest.instance%1").arg(QCoreApplication::applicationPid());
        if (!bus.registerService(svc))
            return;
    }
    m_serviceName = svc;
    m_registered = true;
}

void MprisController::unregisterService() {
    if (!m_registered)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        if (!m_serviceName.isEmpty())
            bus.unregisterService(m_serviceName);
        bus.unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
    }
    m_registered = false;
    m_serviceName.clear();
}

void MprisController::emitPropertiesChanged(const QVariantMap& changedProps) {
    if (!m_registered || changedProps.isEmpty())
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusMessage sig = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
    sig << QStringLiteral("org.mpris.MediaPlayer2.Player") << changedProps << QStringList{};
    bus.send(sig);
}

void MprisController::refreshArtFile(const QString& localPath) {
    m_artUrl.clear();
#ifdef NEST_HAS_TAGLIB
    if (localPath.isEmpty())
        return;
    const QFileInfo fi(localPath);
    if (!fi.exists())
        return;

    QByteArray imgData;
    const QString suffix = fi.suffix().toLower();
    const QByteArray native = QFile::encodeName(localPath);
    if (suffix == QLatin1String("mp3")) {
        TagLib::MPEG::File f(native.constData());
        if (f.ID3v2Tag()) {
            const auto frames = f.ID3v2Tag()->frameList("APIC");
            if (!frames.isEmpty()) {
                if (const auto* apic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frames.front())) {
                    imgData = QByteArray(apic->picture().data(), static_cast<int>(apic->picture().size()));
                }
            }
        }
    } else if (suffix == QLatin1String("flac")) {
        TagLib::FLAC::File f(native.constData());
        const auto pics = f.pictureList();
        if (!pics.isEmpty() && pics.front()) {
            const auto& v = pics.front()->data();
            imgData = QByteArray(v.data(), static_cast<int>(v.size()));
        }
    }

    if (!imgData.isEmpty()) {
        QImage img;
        if (img.loadFromData(imgData)) {
            const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
            const QByteArray hash = QCryptographicHash::hash(localPath.toUtf8(), QCryptographicHash::Md5).toHex();
            const QString artPath = tmpDir + QStringLiteral("/nest_mpris_art_") + QString::fromLatin1(hash) + QStringLiteral(".png");
            if (img.save(artPath, "PNG"))
                m_artUrl = QUrl::fromLocalFile(artPath).toString();
        }
    }
#else
    Q_UNUSED(localPath);
#endif
}

QVariantMap MprisController::buildMetadata() const {
    QVariantMap map;
    map.insert(QStringLiteral("mpris:trackid"), QVariant::fromValue(m_trackPath));
    if (m_durationMs > 0)
        map.insert(QStringLiteral("mpris:length"), QVariant::fromValue(static_cast<qlonglong>(m_durationMs) * 1000LL));
    if (!m_title.isEmpty())
        map.insert(QStringLiteral("xesam:title"), m_title);
    if (!m_artist.isEmpty())
        map.insert(QStringLiteral("xesam:artist"), QStringList{ m_artist });
    if (!m_album.isEmpty())
        map.insert(QStringLiteral("xesam:album"), m_album);
    if (!m_mediaUrl.isEmpty())
        map.insert(QStringLiteral("xesam:url"), m_mediaUrl);
    if (!m_artUrl.isEmpty())
        map.insert(QStringLiteral("mpris:artUrl"), m_artUrl);
    return map;
}

void MprisController::updateTrack(const QString& path, const QString& title, const QString& artist,
    const QString& album, qint64 durationMs, bool playing, bool canNext, bool canPrev, bool canSeek) {
    if (path.isEmpty()) {
        setActive(false);
        return;
    }

    const QString nextUrl = QUrl::fromLocalFile(path).toString();
    const bool trackChanged = (nextUrl != m_mediaUrl);
    if (trackChanged) {
        m_mediaUrl = nextUrl;
        m_trackPath = QDBusObjectPath(QStringLiteral("/dev/nest/track/%1").arg(++m_trackCounter));
        refreshArtFile(path);
    }

    m_title = title;
    m_artist = artist;
    m_album = album;
    m_durationMs = std::max<qint64>(0, durationMs);
    m_canGoNext = canNext;
    m_canGoPrevious = canPrev;
    m_canSeek = canSeek;
    m_playbackStatus = playing ? QStringLiteral("Playing") : QStringLiteral("Paused");
    m_active = true;

    registerService();
    emit stateChanged();
    emitPropertiesChanged({
        { QStringLiteral("PlaybackStatus"), m_playbackStatus },
        { QStringLiteral("CanGoNext"), m_canGoNext },
        { QStringLiteral("CanGoPrevious"), m_canGoPrevious },
        { QStringLiteral("CanPlay"), m_active },
        { QStringLiteral("CanPause"), m_active },
        { QStringLiteral("CanSeek"), m_canSeek },
        { QStringLiteral("Metadata"), buildMetadata() },
    });
}

void MprisController::notifySeeked(qint64 positionMs) {
    m_positionMs = std::max<qint64>(0, positionMs);
    emit positionMsChanged();
    if (m_registered) {
        if (auto* adaptor = findChild<MprisPlayerAdaptor*>())
            emit adaptor->Seeked(static_cast<qlonglong>(m_positionMs) * 1000LL);
    }
}

void MprisController::setActive(bool v) {
    if (m_active == v)
        return;
    m_active = v;
    if (v) {
        registerService();
    } else {
        m_playbackStatus = QStringLiteral("Stopped");
        m_mediaUrl.clear();
        m_title.clear();
        m_artist.clear();
        m_album.clear();
        m_artUrl.clear();
        m_durationMs = 0;
        m_positionMs = 0;
        emitPropertiesChanged({
            { QStringLiteral("PlaybackStatus"), m_playbackStatus },
            { QStringLiteral("CanPlay"), false },
            { QStringLiteral("CanPause"), false },
            { QStringLiteral("Metadata"), QVariantMap{} },
        });
        unregisterService();
    }
    emit stateChanged();
}

void MprisController::setPlaybackStatus(const QString& status) {
    if (m_playbackStatus == status)
        return;
    m_playbackStatus = status;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("PlaybackStatus"), m_playbackStatus } });
}

void MprisController::setLoopStatus(const QString& loop) {
    if (m_loopStatus == loop)
        return;
    m_loopStatus = loop;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("LoopStatus"), m_loopStatus } });
}

void MprisController::setShuffle(bool v) {
    if (m_shuffle == v)
        return;
    m_shuffle = v;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("Shuffle"), m_shuffle } });
}

void MprisController::setVolume(double v) {
    const double c = std::clamp(v, 0.0, 1.0);
    if (qFuzzyCompare(m_volume + 1.0, c + 1.0))
        return;
    m_volume = c;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("Volume"), m_volume } });
}

void MprisController::setPositionMs(qint64 ms) {
    const qint64 c = std::max<qint64>(0, ms);
    if (m_positionMs == c)
        return;
    m_positionMs = c;
    emit positionMsChanged();
}

void MprisController::setDurationMs(qint64 ms) {
    const qint64 c = std::max<qint64>(0, ms);
    if (m_durationMs == c)
        return;
    m_durationMs = c;
    emit stateChanged();
    if (m_active)
        emitPropertiesChanged({ { QStringLiteral("Metadata"), buildMetadata() } });
}

void MprisController::setCanGoNext(bool v) {
    if (m_canGoNext == v)
        return;
    m_canGoNext = v;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("CanGoNext"), m_canGoNext } });
}

void MprisController::setCanGoPrevious(bool v) {
    if (m_canGoPrevious == v)
        return;
    m_canGoPrevious = v;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("CanGoPrevious"), m_canGoPrevious } });
}

void MprisController::setCanSeek(bool v) {
    if (m_canSeek == v)
        return;
    m_canSeek = v;
    emit stateChanged();
    emitPropertiesChanged({ { QStringLiteral("CanSeek"), m_canSeek } });
}

void MprisController::setTitle(const QString& t) {
    if (m_title == t)
        return;
    m_title = t;
    emit stateChanged();
    if (m_active)
        emitPropertiesChanged({ { QStringLiteral("Metadata"), buildMetadata() } });
}

void MprisController::setArtist(const QString& a) {
    if (m_artist == a)
        return;
    m_artist = a;
    emit stateChanged();
    if (m_active)
        emitPropertiesChanged({ { QStringLiteral("Metadata"), buildMetadata() } });
}

void MprisController::setAlbum(const QString& a) {
    if (m_album == a)
        return;
    m_album = a;
    emit stateChanged();
    if (m_active)
        emitPropertiesChanged({ { QStringLiteral("Metadata"), buildMetadata() } });
}

void MprisController::setMediaUrl(const QString& url) {
    if (m_mediaUrl == url)
        return;
    m_mediaUrl = url;
    emit stateChanged();
}

} // namespace nest::core

#include "mpriscontroller.moc"
