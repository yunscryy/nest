#include "propertieshelper.hpp"

#include <QtConcurrent/QtConcurrent>
#include <qcryptographichash.h>
#include <qdir.h>
#include <qendian.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qimagereader.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmimedatabase.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qstandardpaths.h>
#include <qstringconverter.h>
#include <qthreadpool.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include "appcontroller.hpp"
#include "archivehelper.hpp"
#include "formatutils.hpp"
#include "i18n.hpp"
#include "pluginmanager.hpp"

#ifdef NEST_HAS_TAGLIB
#include <audioproperties.h>
#include <fileref.h>
#include <tag.h>
#endif

#ifdef NEST_HAS_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

namespace nest::core {

namespace {

QString formatPermissionsFromUnix(mode_t mode) {
    auto triad = [&](mode_t r, mode_t w, mode_t x) {
        QString s;
        s += (mode & r) ? QLatin1Char('r') : QLatin1Char('-');
        s += (mode & w) ? QLatin1Char('w') : QLatin1Char('-');
        s += (mode & x) ? QLatin1Char('x') : QLatin1Char('-');
        return s;
    };
    return triad(S_IRUSR, S_IWUSR, S_IXUSR) + triad(S_IRGRP, S_IWGRP, S_IXGRP) + triad(S_IROTH, S_IWOTH, S_IXOTH);
}

QString formatMediaDuration(double secs) {
    if (secs <= 0.0)
        return {};
    const qint64 total = static_cast<qint64>(std::llround(secs));
    const qint64 h = total / 3600;
    const qint64 m = (total % 3600) / 60;
    const qint64 s = total % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

void appendMetaRow(QVariantList& rows, const QString& key, const QString& value) {
    const QString clean = value.trimmed();
    if (clean.isEmpty())
        return;
    rows.append(QVariantMap{
        { QStringLiteral("key"), key },
        { QStringLiteral("label"), I18n::instance()->tr(key) },
        { QStringLiteral("value"), clean },
    });
}

void parseJpegExif(const QString& path, QVariantList& rows) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray buf = f.read(131072);
    f.close();
    if (buf.size() < 12 || static_cast<uchar>(buf[0]) != 0xFF || static_cast<uchar>(buf[1]) != 0xD8)
        return;

    const uchar* data = reinterpret_cast<const uchar*>(buf.constData());
    const int size = buf.size();
    int pos = 2;
    int tiffStart = -1;
    int tiffLen = 0;

    while (pos + 4 <= size) {
        if (data[pos] != 0xFF)
            break;
        while (pos < size && data[pos] == 0xFF)
            ++pos;
        if (pos >= size)
            break;
        const uchar marker = data[pos++];
        if (marker == 0xD9 || marker == 0xDA)
            break;
        if (marker >= 0xD0 && marker <= 0xD7)
            continue;
        if (pos + 2 > size)
            break;
        const int segLen = (static_cast<int>(data[pos]) << 8) | static_cast<int>(data[pos + 1]);
        if (segLen < 2 || pos + segLen > size)
            break;
        if (marker == 0xE1 && segLen >= 16 && std::memcmp(data + pos + 2, "Exif\0\0", 6) == 0) {
            tiffStart = pos + 8;
            tiffLen = segLen - 8;
            break;
        }
        pos += segLen;
    }

    if (tiffStart < 0 || tiffLen < 8 || tiffStart + tiffLen > size)
        return;

    const uchar* tiff = data + tiffStart;
    bool littleEndian = false;
    if (tiff[0] == 'I' && tiff[1] == 'I')
        littleEndian = true;
    else if (tiff[0] == 'M' && tiff[1] == 'M')
        littleEndian = false;
    else
        return;

    auto readU16 = [&](int off) -> quint16 {
        if (off < 0 || off + 2 > tiffLen)
            return 0;
        return littleEndian ? qFromLittleEndian<quint16>(tiff + off) : qFromBigEndian<quint16>(tiff + off);
    };
    auto readU32 = [&](int off) -> quint32 {
        if (off < 0 || off + 4 > tiffLen)
            return 0;
        return littleEndian ? qFromLittleEndian<quint32>(tiff + off) : qFromBigEndian<quint32>(tiff + off);
    };

    if (readU16(2) != 42)
        return;

    QString make, model, dateStr, exposure, fnumber, iso, focal;

    auto readAsciiTag = [&](int entryOff, quint32 count) -> QString {
        if (count == 0)
            return {};
        int dataOff = (count <= 4) ? (entryOff + 8) : static_cast<int>(readU32(entryOff + 8));
        if (dataOff < 0 || dataOff + static_cast<int>(count) > tiffLen)
            return {};
        QByteArray ba(reinterpret_cast<const char*>(tiff + dataOff), static_cast<int>(count));
        const int nul = ba.indexOf('\0');
        if (nul >= 0)
            ba.truncate(nul);
        return QString::fromLatin1(ba).trimmed();
    };

    auto readRational = [&](int entryOff, quint32* num, quint32* den) -> bool {
        const quint32 off = readU32(entryOff + 8);
        if (static_cast<int>(off) < 0 || static_cast<int>(off) + 8 > tiffLen)
            return false;
        *num = readU32(static_cast<int>(off));
        *den = readU32(static_cast<int>(off) + 4);
        return *den != 0;
    };

    quint32 exifIfdOff = 0;
    auto parseIfd = [&](int ifdOff, bool isExifSub) {
        if (ifdOff < 8 || ifdOff + 2 > tiffLen)
            return;
        const quint16 count = readU16(ifdOff);
        for (quint16 i = 0; i < count; ++i) {
            const int eOff = ifdOff + 2 + i * 12;
            if (eOff + 12 > tiffLen)
                break;
            const quint16 tag = readU16(eOff);
            const quint16 type = readU16(eOff + 2);
            const quint32 cnt = readU32(eOff + 4);

            if (!isExifSub) {
                if (tag == 0x010F && type == 2)
                    make = readAsciiTag(eOff, cnt);
                else if (tag == 0x0110 && type == 2)
                    model = readAsciiTag(eOff, cnt);
                else if (tag == 0x0132 && type == 2 && dateStr.isEmpty())
                    dateStr = readAsciiTag(eOff, cnt);
                else if (tag == 0x8769)
                    exifIfdOff = readU32(eOff + 8);
            } else {
                if (tag == 0x9003 && type == 2) {
                    dateStr = readAsciiTag(eOff, cnt);
                } else if (tag == 0x829A && (type == 5 || type == 10)) {
                    quint32 n = 0, d = 0;
                    if (readRational(eOff, &n, &d)) {
                        if (n < d && n > 0) {
                            const qint64 inv = std::llround(static_cast<double>(d) / static_cast<double>(n));
                            exposure = QStringLiteral("1/%1 s").arg(inv);
                        } else {
                            exposure = QStringLiteral("%1 s").arg(QString::number(static_cast<double>(n) / d, 'g', 3));
                        }
                    }
                } else if (tag == 0x829D && (type == 5 || type == 10)) {
                    quint32 n = 0, d = 0;
                    if (readRational(eOff, &n, &d))
                        fnumber = QStringLiteral("f/%1").arg(QString::number(static_cast<double>(n) / d, 'g', 3));
                } else if ((tag == 0x8827 || tag == 0x8833) && type == 3 && iso.isEmpty()) {
                    const quint16 val = (cnt <= 2) ? readU16(eOff + 8) : 0;
                    if (val > 0)
                        iso = QString::number(val);
                } else if (tag == 0x920A && (type == 5 || type == 10)) {
                    quint32 n = 0, d = 0;
                    if (readRational(eOff, &n, &d))
                        focal = QStringLiteral("%1 mm").arg(QString::number(static_cast<double>(n) / d, 'g', 4));
                }
            }
        }
    };

    const quint32 ifd0Off = readU32(4);
    parseIfd(static_cast<int>(ifd0Off), false);
    if (exifIfdOff > 0)
        parseIfd(static_cast<int>(exifIfdOff), true);

    QString camera = model;
    if (!make.isEmpty() && !model.startsWith(make, Qt::CaseInsensitive))
        camera = (make + QLatin1Char(' ') + model).trimmed();
    if (camera.isEmpty())
        camera = make;

    appendMetaRow(rows, QStringLiteral("meta_camera"), camera);
    if (!dateStr.isEmpty()) {
        QDateTime dt = QDateTime::fromString(dateStr, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
        appendMetaRow(rows, QStringLiteral("meta_taken"), dt.isValid() ? formatDateTime(dt) : dateStr);
    }
    if (!exposure.isEmpty() || !fnumber.isEmpty()) {
        QStringList expParts;
        if (!fnumber.isEmpty())
            expParts.append(fnumber);
        if (!exposure.isEmpty())
            expParts.append(exposure);
        appendMetaRow(rows, QStringLiteral("meta_exposure"), expParts.join(QStringLiteral(" · ")));
    }
    appendMetaRow(rows, QStringLiteral("meta_iso"), iso);
    appendMetaRow(rows, QStringLiteral("meta_focal"), focal);
}

QJsonObject runFfprobeJson(const QString& path) {
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffprobe.isEmpty())
        return {};
    QProcess proc;
    proc.start(ffprobe, {
        QStringLiteral("-v"), QStringLiteral("quiet"),
        QStringLiteral("-print_format"), QStringLiteral("json"),
        QStringLiteral("-show_format"),
        QStringLiteral("-show_streams"),
        path,
    });
    if (!proc.waitForFinished(3500) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
    return doc.isObject() ? doc.object() : QJsonObject{};
}

QString tagStringCi(const QJsonObject& tags, const QString& key) {
    for (auto it = tags.constBegin(); it != tags.constEnd(); ++it) {
        if (it.key().compare(key, Qt::CaseInsensitive) == 0)
            return it.value().toString().trimmed();
    }
    return {};
}

void extractVideoMetadata(const QString& path, QVariantList& rows) {
    const QJsonObject obj = runFfprobeJson(path);
    if (obj.isEmpty())
        return;

    const QJsonArray streams = obj.value(QLatin1String("streams")).toArray();
    const QJsonObject fmt = obj.value(QLatin1String("format")).toObject();

    QString dims, fpsStr, vCodec, aCodec;
    for (const QJsonValue& sv : streams) {
        const QJsonObject st = sv.toObject();
        const QString kind = st.value(QLatin1String("codec_type")).toString();
        if (kind == QLatin1String("video") && vCodec.isEmpty()) {
            const int w = st.value(QLatin1String("width")).toInt();
            const int h = st.value(QLatin1String("height")).toInt();
            if (w > 0 && h > 0)
                dims = QStringLiteral("%1 × %2").arg(w).arg(h);
            vCodec = st.value(QLatin1String("codec_name")).toString().toUpper();
            const QString rateStr = st.value(QLatin1String("avg_frame_rate")).toString();
            const QStringList parts = rateStr.split(QLatin1Char('/'));
            if (parts.size() == 2) {
                const double num = parts[0].toDouble();
                const double den = parts[1].toDouble();
                if (num > 0.0 && den > 0.0) {
                    const double fps = num / den;
                    fpsStr = QStringLiteral("%1 fps").arg(QString::number(fps, 'f', std::abs(fps - std::round(fps)) < 0.05 ? 0 : 2));
                }
            }
        } else if (kind == QLatin1String("audio") && aCodec.isEmpty()) {
            aCodec = st.value(QLatin1String("codec_name")).toString().toUpper();
        }
    }

    appendMetaRow(rows, QStringLiteral("meta_dimensions"), dims);
    const double dur = fmt.value(QLatin1String("duration")).toString().toDouble();
    appendMetaRow(rows, QStringLiteral("meta_duration"), formatMediaDuration(dur));
    appendMetaRow(rows, QStringLiteral("meta_fps"), fpsStr);
    appendMetaRow(rows, QStringLiteral("meta_video_codec"), vCodec);
    appendMetaRow(rows, QStringLiteral("meta_audio_codec"), aCodec);
    const qint64 bps = fmt.value(QLatin1String("bit_rate")).toString().toLongLong();
    if (bps > 0) {
        const double kbps = static_cast<double>(bps) / 1000.0;
        const QString brStr = kbps >= 1000.0
            ? QStringLiteral("%1 Mbps").arg(QString::number(kbps / 1000.0, 'f', 1))
            : QStringLiteral("%1 kbps").arg(std::llround(kbps));
        appendMetaRow(rows, QStringLiteral("meta_bitrate"), brStr);
    }
}

void extractAudioMetadata(const QString& path, QVariantList& rows) {
    QString title, artist, album, year, genre, dur, bitrate, sampleRate, channels;

#ifdef NEST_HAS_TAGLIB
    const QByteArray encoded = QFile::encodeName(path);
    TagLib::FileRef ref(encoded.constData(), true);
    if (!ref.isNull()) {
        if (const TagLib::Tag* tag = ref.tag()) {
            title = QString::fromStdString(tag->title().to8Bit(true)).trimmed();
            artist = QString::fromStdString(tag->artist().to8Bit(true)).trimmed();
            album = QString::fromStdString(tag->album().to8Bit(true)).trimmed();
            if (tag->year() > 0)
                year = QString::number(tag->year());
            genre = QString::fromStdString(tag->genre().to8Bit(true)).trimmed();
        }
        if (const TagLib::AudioProperties* ap = ref.audioProperties()) {
            if (ap->lengthInSeconds() > 0)
                dur = formatMediaDuration(ap->lengthInSeconds());
            if (ap->bitrate() > 0)
                bitrate = QStringLiteral("%1 kbps").arg(ap->bitrate());
            if (ap->sampleRate() > 0)
                sampleRate = QStringLiteral("%1 Hz").arg(ap->sampleRate());
            if (ap->channels() > 0)
                channels = QString::number(ap->channels());
        }
    }
#endif

    if (dur.isEmpty() || artist.isEmpty() || title.isEmpty()) {
        const QJsonObject obj = runFfprobeJson(path);
        const QJsonObject fmt = obj.value(QLatin1String("format")).toObject();
        const QJsonObject tags = fmt.value(QLatin1String("tags")).toObject();
        if (title.isEmpty())
            title = tagStringCi(tags, QStringLiteral("title"));
        if (artist.isEmpty())
            artist = tagStringCi(tags, QStringLiteral("artist"));
        if (album.isEmpty())
            album = tagStringCi(tags, QStringLiteral("album"));
        if (year.isEmpty())
            year = tagStringCi(tags, QStringLiteral("date")).left(4);
        if (genre.isEmpty())
            genre = tagStringCi(tags, QStringLiteral("genre"));
        if (dur.isEmpty())
            dur = formatMediaDuration(fmt.value(QLatin1String("duration")).toString().toDouble());
        if (bitrate.isEmpty()) {
            const qint64 bps = fmt.value(QLatin1String("bit_rate")).toString().toLongLong();
            if (bps > 0)
                bitrate = QStringLiteral("%1 kbps").arg(std::llround(static_cast<double>(bps) / 1000.0));
        }
        const QJsonArray streams = obj.value(QLatin1String("streams")).toArray();
        for (const QJsonValue& sv : streams) {
            const QJsonObject st = sv.toObject();
            if (st.value(QLatin1String("codec_type")).toString() == QLatin1String("audio")) {
                if (sampleRate.isEmpty()) {
                    const int sr = st.value(QLatin1String("sample_rate")).toString().toInt();
                    if (sr > 0)
                        sampleRate = QStringLiteral("%1 Hz").arg(sr);
                }
                if (channels.isEmpty()) {
                    const int ch = st.value(QLatin1String("channels")).toInt();
                    if (ch > 0)
                        channels = QString::number(ch);
                }
                break;
            }
        }
    }

    appendMetaRow(rows, QStringLiteral("meta_title"), title);
    appendMetaRow(rows, QStringLiteral("meta_artist"), artist);
    appendMetaRow(rows, QStringLiteral("meta_album"), album);
    appendMetaRow(rows, QStringLiteral("meta_year"), year);
    appendMetaRow(rows, QStringLiteral("meta_genre"), genre);
    appendMetaRow(rows, QStringLiteral("meta_duration"), dur);
    appendMetaRow(rows, QStringLiteral("meta_bitrate"), bitrate);
    appendMetaRow(rows, QStringLiteral("meta_sample_rate"), sampleRate);
    appendMetaRow(rows, QStringLiteral("meta_channels"), channels);
}

void extractArchiveMetadata(const QString& path, QVariantList& rows) {
    QString fmtName;
    int entryCount = 0;
    qint64 uncompressed = 0;
    bool capped = false;

#ifdef NEST_HAS_LIBARCHIVE
    struct archive* a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    const QByteArray encoded = QFile::encodeName(path);
    if (archive_read_open_filename(a, encoded.constData(), 16384) == ARCHIVE_OK) {
        struct archive_entry* entry = nullptr;
        while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
            if (fmtName.isEmpty()) {
                if (const char* fn = archive_format_name(a))
                    fmtName = QString::fromUtf8(fn);
            }
            ++entryCount;
            if (archive_entry_size_is_set(entry))
                uncompressed += std::max<qint64>(0, static_cast<qint64>(archive_entry_size(entry)));
            archive_read_data_skip(a);
            if (entryCount >= 25000) {
                capped = true;
                break;
            }
        }
    }
    archive_read_close(a);
    archive_read_free(a);
#endif

    if (entryCount == 0) {
        QList<ArchiveItemEntry> topEntries;
        bool needsPw = false;
        QString err;
        if (ArchiveHelper::listDirectory(path, QString(), ArchiveHelper::archivePassword(path),
                &topEntries, &needsPw, &err) && !topEntries.isEmpty()) {
            entryCount = static_cast<int>(topEntries.size());
            for (const ArchiveItemEntry& e : std::as_const(topEntries))
                uncompressed += std::max<qint64>(0, e.size);
        }
    }

    if (fmtName.isEmpty())
        fmtName = QFileInfo(path).suffix().toUpper();
    appendMetaRow(rows, QStringLiteral("meta_archive_format"), fmtName);
    if (entryCount > 0) {
        const QString countStr = capped
            ? (I18n::instance()->pluralItems(entryCount) + QLatin1Char('+'))
            : I18n::instance()->pluralItems(entryCount);
        appendMetaRow(rows, QStringLiteral("meta_archive_entries"), countStr);
    }
    if (uncompressed > 0)
        appendMetaRow(rows, QStringLiteral("meta_uncompressed_size"), formatBytes(uncompressed));
}

void extractTextMetadata(const QString& path, QVariantList& rows) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray raw = f.read(2 * 1024 * 1024);
    f.close();
    if (raw.isEmpty()) {
        appendMetaRow(rows, QStringLiteral("meta_lines"), QStringLiteral("0"));
        appendMetaRow(rows, QStringLiteral("meta_words"), QStringLiteral("0"));
        appendMetaRow(rows, QStringLiteral("meta_encoding"), QStringLiteral("UTF-8"));
        return;
    }

    QString encoding = QStringLiteral("UTF-8");
    QString text;
    if (raw.startsWith("\xEF\xBB\xBF")) {
        encoding = QStringLiteral("UTF-8 BOM");
        text = QString::fromUtf8(raw.constData() + 3, raw.size() - 3);
    } else if (raw.startsWith("\xFF\xFE")) {
        encoding = QStringLiteral("UTF-16 LE");
        QStringDecoder dec(QStringDecoder::Utf16LE);
        text = dec.decode(raw.mid(2));
    } else if (raw.startsWith("\xFE\xFF")) {
        encoding = QStringLiteral("UTF-16 BE");
        QStringDecoder dec(QStringDecoder::Utf16BE);
        text = dec.decode(raw.mid(2));
    } else {
        if (raw.indexOf('\0') >= 0)
            return; // binary data
        QStringDecoder dec(QStringDecoder::Utf8);
        text = dec.decode(raw);
        if (dec.hasError()) {
            encoding = QStringLiteral("Latin-1 / 8-bit");
            text = QString::fromLatin1(raw);
        }
    }

    qint64 lfCount = 0;
    qint64 crlfCount = 0;
    qint64 lines = 0;
    qint64 words = 0;
    bool inWord = false;

    const qsizetype len = text.size();
    for (qsizetype i = 0; i < len; ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\n')) {
            ++lines;
            if (i > 0 && text.at(i - 1) == QLatin1Char('\r'))
                ++crlfCount;
            else
                ++lfCount;
        }
        const bool ws = c.isSpace();
        if (!ws && !inWord) {
            ++words;
            inWord = true;
        } else if (ws) {
            inWord = false;
        }
    }
    if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n')))
        ++lines;

    const bool truncated = QFileInfo(path).size() > raw.size();
    const QString suffix = truncated ? QStringLiteral("+") : QString();
    appendMetaRow(rows, QStringLiteral("meta_lines"), QString::number(lines) + suffix);
    appendMetaRow(rows, QStringLiteral("meta_words"), QString::number(words) + suffix);
    appendMetaRow(rows, QStringLiteral("meta_encoding"), encoding);
    if (crlfCount > 0 || lfCount > 0) {
        const QString le = (crlfCount > 0 && lfCount > 0)
            ? QStringLiteral("Mixed (LF/CRLF)")
            : (crlfCount > 0 ? QStringLiteral("CRLF") : QStringLiteral("LF"));
        appendMetaRow(rows, QStringLiteral("meta_line_endings"), le);
    }
}

void extractPdfMetadata(const QString& path, QVariantList& rows) {
    QString pages, title, author;

    const QString pdfinfo = QStandardPaths::findExecutable(QStringLiteral("pdfinfo"));
    if (!pdfinfo.isEmpty()) {
        QProcess proc;
        proc.start(pdfinfo, { path });
        if (proc.waitForFinished(2000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
            for (const QString& l : lines) {
                const int col = l.indexOf(QLatin1Char(':'));
                if (col <= 0)
                    continue;
                const QString k = l.left(col).trimmed().toLower();
                const QString v = l.mid(col + 1).trimmed();
                if (k == QLatin1String("pages"))
                    pages = v;
                else if (k == QLatin1String("title"))
                    title = v;
                else if (k == QLatin1String("author"))
                    author = v;
            }
        }
    }

    if (pages.isEmpty()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            QByteArray sample = f.read(524288);
            const qint64 sz = f.size();
            if (sz > 524288 && f.seek(std::max<qint64>(0, sz - 262144)))
                sample.append(f.read(262144));
            f.close();

            static const QRegularExpression kPagesRe(QStringLiteral("/Type\\s*/Pages\\b[^>]*?/Count\\s+(\\d+)"));
            static const QRegularExpression kCountRe(QStringLiteral("/Count\\s+(\\d+)"));
            int maxPages = 0;
            auto it = kPagesRe.globalMatch(QString::fromLatin1(sample));
            while (it.hasNext()) {
                const auto m = it.next();
                maxPages = std::max(maxPages, m.captured(1).toInt());
            }
            if (maxPages == 0) {
                auto it2 = kCountRe.globalMatch(QString::fromLatin1(sample));
                while (it2.hasNext())
                    maxPages = std::max(maxPages, it2.next().captured(1).toInt());
            }
            if (maxPages > 0)
                pages = QString::number(maxPages);
        }
    }

    appendMetaRow(rows, QStringLiteral("meta_pages"), pages);
    appendMetaRow(rows, QStringLiteral("meta_pdf_title"), title);
    appendMetaRow(rows, QStringLiteral("meta_pdf_author"), author);
}

void extractElfMetadata(const QString& path, QVariantList& rows) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray hdr = f.read(64);
    f.close();
    if (hdr.size() < 24 || hdr[0] != 0x7F || hdr[1] != 'E' || hdr[2] != 'L' || hdr[3] != 'F')
        return;

    const bool is64 = (static_cast<uchar>(hdr[4]) == 2);
    const bool le = (static_cast<uchar>(hdr[5]) != 2);
    auto readU16 = [&](int off) -> quint16 {
        const uchar* d = reinterpret_cast<const uchar*>(hdr.constData() + off);
        return le ? qFromLittleEndian<quint16>(d) : qFromBigEndian<quint16>(d);
    };
    const quint16 eType = readU16(16);
    const quint16 eMachine = readU16(18);

    QString arch;
    switch (eMachine) {
    case 0x3E: arch = QStringLiteral("x86_64 (64-bit)"); break;
    case 0x03: arch = QStringLiteral("x86 (32-bit)"); break;
    case 0xB7: arch = QStringLiteral("AArch64 (64-bit)"); break;
    case 0x28: arch = QStringLiteral("ARM (32-bit)"); break;
    case 0xF3: arch = is64 ? QStringLiteral("RISC-V (64-bit)") : QStringLiteral("RISC-V (32-bit)"); break;
    default: arch = QStringLiteral("ELF %1").arg(is64 ? QStringLiteral("64-bit") : QStringLiteral("32-bit")); break;
    }

    QString binType;
    if (eType == 2)
        binType = QStringLiteral("Executable");
    else if (eType == 3)
        binType = path.contains(QLatin1String(".so")) ? QStringLiteral("Shared library") : QStringLiteral("PIE Executable / Shared object");
    else if (eType == 1)
        binType = QStringLiteral("Relocatable object");

    appendMetaRow(rows, QStringLiteral("meta_elf_arch"), arch);
    appendMetaRow(rows, QStringLiteral("meta_elf_type"), binType);
}

void extractDesktopMetadata(const QString& path, QVariantList& rows) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    bool inDesktopEntry = false;
    QString name, execStr, comment;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            inDesktopEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inDesktopEntry)
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString k = line.left(eq).trimmed();
        const QString v = line.mid(eq + 1).trimmed();
        if (k == QLatin1String("Name") && name.isEmpty())
            name = v;
        else if (k == QLatin1String("Exec") && execStr.isEmpty())
            execStr = v;
        else if (k == QLatin1String("Comment") && comment.isEmpty())
            comment = v;
    }
    appendMetaRow(rows, QStringLiteral("meta_desktop_name"), name);
    appendMetaRow(rows, QStringLiteral("meta_desktop_exec"), execStr);
    appendMetaRow(rows, QStringLiteral("meta_desktop_comment"), comment);
}

void measureRecursiveNoFollow(const QString& path, qint64& totalBytes, qint64& fileCount, qint64& dirCount,
    const std::atomic_bool& cancelled) {
    if (cancelled.load())
        return;

    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        ++fileCount;
        return;
    }
    if (fi.isDir()) {
        ++dirCount;
        QDir dir(path);
        const QFileInfoList entries =
            dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo& entry : entries) {
            if (cancelled.load())
                return;
            measureRecursiveNoFollow(entry.filePath(), totalBytes, fileCount, dirCount, cancelled);
        }
        return;
    }
    ++fileCount;
    totalBytes += std::max<qint64>(0, fi.size());
}

} // namespace

PropertiesHelper::PropertiesHelper(QObject* parent)
    : QObject(parent) {}

PropertiesHelper::~PropertiesHelper() {
    cancel();
}

void PropertiesHelper::cancel() {
    ++m_generation;
    ++m_metaGen;
    ++m_hashGen;
    if (m_cancelFlag)
        m_cancelFlag->store(true);
    if (m_calculating) {
        m_calculating = false;
        emit sizeChanged();
    }
    if (m_metadataLoading) {
        m_metadataLoading = false;
        emit metadataChanged();
    }
    if (m_hashesLoading || m_hashesCalculated || !m_sha256Hash.isEmpty() || !m_md5Hash.isEmpty()) {
        m_hashesLoading = false;
        m_hashesCalculated = false;
        m_sha256Hash.clear();
        m_md5Hash.clear();
        emit hashesChanged();
    }
}

void PropertiesHelper::refreshPermissionsFromStat() {
    m_ownerName.clear();
    m_groupName.clear();
    m_unixMode = 0;
    m_octalPermissions.clear();
    m_canEditPermissions = false;

    if (!m_singleFile || m_targetPath.isEmpty())
        return;

    struct stat st{};
    const QByteArray encoded = QFile::encodeName(m_targetPath);
    if (::lstat(encoded.constData(), &st) != 0)
        return;

    if (const struct passwd* pw = ::getpwuid(st.st_uid))
        m_ownerName = QString::fromLocal8Bit(pw->pw_name);
    else
        m_ownerName = QString::number(st.st_uid);

    if (const struct group* gr = ::getgrgid(st.st_gid))
        m_groupName = QString::fromLocal8Bit(gr->gr_name);
    else
        m_groupName = QString::number(st.st_gid);

    m_unixMode = static_cast<int>(st.st_mode & 0777);
    m_octalPermissions = QString::number(m_unixMode, 8).rightJustified(4, QLatin1Char('0'));
    m_permissionsLabel = formatPermissionsFromUnix(st.st_mode);
    m_executable = (m_unixMode & S_IXUSR) != 0;
    const uid_t euid = ::geteuid();
    m_canEditPermissions = !m_isSymlink && (st.st_uid == euid || euid == 0);
    m_canToggleExecutable = !m_isDir && m_canEditPermissions;
}

QVariantList PropertiesHelper::extractMetadataSync(const QString& path, const QString& mimeType) {
    QVariantList rows;
    if (path.isEmpty() || !QFileInfo::exists(path))
        return rows;

    const QString mime = mimeType.trimmed().toLower();
    const QString lowPath = path.toLower();

    auto appendPluginMeta = [&]() {
        const QVariantList extra = PluginManager::instance()->extractMetadata(path, mimeType);
        if (!extra.isEmpty())
            rows.append(extra);
    };

    if (mime.startsWith(QLatin1String("image/"))) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize sz = reader.size();
        const QByteArray fmt = reader.format().toUpper();
        if (sz.isValid()) {
            const QString dim = fmt.isEmpty()
                ? QStringLiteral("%1 × %2").arg(sz.width()).arg(sz.height())
                : QStringLiteral("%1 × %2 (%3)").arg(sz.width()).arg(sz.height()).arg(QString::fromLatin1(fmt));
            appendMetaRow(rows, QStringLiteral("meta_dimensions"), dim);
        }
        if (fmt == QByteArrayLiteral("JPEG") || fmt == QByteArrayLiteral("JPG") ||
            lowPath.endsWith(QLatin1String(".jpg")) || lowPath.endsWith(QLatin1String(".jpeg"))) {
            parseJpegExif(path, rows);
        }
        appendPluginMeta();
        return rows;
    }

    if (mime.startsWith(QLatin1String("video/"))) {
        extractVideoMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    if (mime.startsWith(QLatin1String("audio/"))) {
        extractAudioMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    if (ArchiveHelper::isArchiveFile(path)) {
        extractArchiveMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    if (mime == QLatin1String("application/pdf") || lowPath.endsWith(QLatin1String(".pdf"))) {
        extractPdfMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    if (mime == QLatin1String("application/x-desktop") || lowPath.endsWith(QLatin1String(".desktop"))) {
        extractDesktopMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    if (mime.contains(QLatin1String("executable")) || mime.contains(QLatin1String("sharedlib")) ||
        mime == QLatin1String("application/x-executable") || mime == QLatin1String("application/x-sharedlib")) {
        extractElfMetadata(path, rows);
        if (!rows.isEmpty()) {
            appendPluginMeta();
            return rows;
        }
    }

    if (mime.startsWith(QLatin1String("text/")) || mime == QLatin1String("application/json") ||
        mime == QLatin1String("application/xml") || mime == QLatin1String("application/javascript") ||
        mime == QLatin1String("application/x-shellscript") || AppController::isTextFile(path)) {
        extractTextMetadata(path, rows);
        appendPluginMeta();
        return rows;
    }

    extractElfMetadata(path, rows);
    appendPluginMeta();
    return rows;
}

void PropertiesHelper::startMetadataExtraction(const QString& path, const QString& mimeType) {
    const quint64 gen = ++m_metaGen;
    m_metadataRows.clear();
    m_metadataLoading = true;
    emit metadataChanged();

    (void)QtConcurrent::run([this, gen, path, mimeType]() {
        const QVariantList extracted = extractMetadataSync(path, mimeType);
        QMetaObject::invokeMethod(
            this,
            [this, gen, extracted]() {
                if (gen != m_metaGen)
                    return;
                m_metadataRows = extracted;
                m_metadataLoading = false;
                emit metadataChanged();
            },
            Qt::QueuedConnection);
    });
}

void PropertiesHelper::inspect(const QStringList& paths) {
    cancel();
    if (paths.isEmpty())
        return;

    QMimeDatabase mimeDb;
    if (paths.size() == 1) {
        const QFileInfo fi(paths.first());
        m_singleFile = true;
        m_targetPath = fi.filePath();
        m_title = fi.fileName().isEmpty() ? fi.filePath() : fi.fileName();
        m_isSymlink = fi.isSymLink();
        m_symlinkTarget = m_isSymlink ? fi.symLinkTarget() : QString();
        m_isDir = !m_isSymlink && fi.isDir();
        m_location = fi.absolutePath();
        m_modifiedLabel = formatDateTime(fi.lastModified());
        refreshPermissionsFromStat();

        if (m_isDir) {
            const auto* t = I18n::instance();
            m_iconName = QStringLiteral("inode-directory");
            m_typeLabel = t->tr(QStringLiteral("folder"));
            m_thumbnailPath.clear();
            m_metadataRows.clear();
            m_metadataLoading = false;
            m_sizeLabel = t->tr(QStringLiteral("dlg_props_calculating"));
            emit changed();
            emit metadataChanged();
            startSizeCalculation(paths);
        } else if (m_isSymlink && fi.isDir()) {
            const auto* t = I18n::instance();
            m_iconName = QStringLiteral("folder-symlink");
            m_typeLabel = t->tr(QStringLiteral("folder"));
            m_thumbnailPath.clear();
            m_metadataRows.clear();
            m_metadataLoading = false;
            const QString bytesWord = t->isRussian() ? QStringLiteral("Б") : QStringLiteral("bytes");
            m_sizeLabel = QStringLiteral("%1 (%2 %3)").arg(formatBytes(fi.size())).arg(fi.size()).arg(bytesWord);
            m_calculating = false;
            emit changed();
            emit metadataChanged();
            emit sizeChanged();
        } else {
            const QMimeType mt = mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchDefault);
            const QString mimeName = mt.name();
            m_iconName = mt.iconName().isEmpty() ? QStringLiteral("application-x-generic") : mt.iconName();
            m_typeLabel = mt.comment().isEmpty() ? mimeName
                                                 : QStringLiteral("%1 (%2)").arg(mt.comment(), mimeName);
            const bool hasThumb = mimeName.startsWith(QLatin1String("image/")) ||
                                  mimeName.startsWith(QLatin1String("video/")) ||
                                  mimeName.startsWith(QLatin1String("audio/"));
            m_thumbnailPath = hasThumb ? fi.filePath() : QString();
            const QString bytesWord = I18n::instance()->isRussian() ? QStringLiteral("Б") : QStringLiteral("bytes");
            m_sizeLabel = QStringLiteral("%1 (%2 %3)").arg(formatBytes(fi.size())).arg(fi.size()).arg(bytesWord);
            m_calculating = false;
            emit changed();
            emit sizeChanged();
            if (!m_isSymlink)
                startMetadataExtraction(fi.filePath(), mimeName);
        }
        return;
    }

    const auto* t = I18n::instance();
    m_singleFile = false;
    m_targetPath.clear();
    m_isDir = false;
    m_isSymlink = false;
    m_symlinkTarget.clear();
    m_executable = false;
    m_canToggleExecutable = false;
    m_canEditPermissions = false;
    m_ownerName.clear();
    m_groupName.clear();
    m_unixMode = 0;
    m_octalPermissions.clear();
    m_metadataRows.clear();
    m_metadataLoading = false;
    m_thumbnailPath.clear();
    m_iconName = QStringLiteral("document-multiple");
    m_title = t->pluralItems(static_cast<int>(paths.size()));
    m_typeLabel = t->tr(QStringLiteral("dlg_props_multiple"));
    m_location = QFileInfo(paths.first()).absolutePath();
    m_modifiedLabel = QStringLiteral("—");
    m_permissionsLabel = QStringLiteral("—");
    m_sizeLabel = t->tr(QStringLiteral("dlg_props_calculating"));
    emit changed();
    emit metadataChanged();
    startSizeCalculation(paths);
}

void PropertiesHelper::startSizeCalculation(const QStringList& paths) {
    m_cancelFlag = std::make_shared<std::atomic_bool>(false);
    const auto cancelFlag = m_cancelFlag;
    const quint64 gen = ++m_generation;

    m_calculating = true;
    emit sizeChanged();

    QThreadPool::globalInstance()->start([this, paths, cancelFlag, gen]() {
        qint64 totalBytes = 0;
        qint64 fileCount = 0;
        qint64 dirCount = 0;
        for (const QString& p : paths) {
            if (cancelFlag->load())
                return;
            measureRecursiveNoFollow(p, totalBytes, fileCount, dirCount, *cancelFlag);
        }
        if (cancelFlag->load())
            return;

        QMetaObject::invokeMethod(
            this,
            [this, gen, totalBytes, fileCount, dirCount]() {
                if (gen != m_generation)
                    return;
                m_calculating = false;
                const auto* t = I18n::instance();
                const qint64 innerDirs = (m_singleFile && m_isDir) ? std::max<qint64>(0, dirCount - 1) : dirCount;
                m_sizeLabel = QStringLiteral("%1 (%2, %3)")
                                  .arg(formatBytes(totalBytes),
                                      t->pluralFiles(static_cast<int>(fileCount)),
                                      t->pluralFolders(static_cast<int>(innerDirs)));
                emit sizeChanged();
            },
            Qt::QueuedConnection);
    });
}

bool PropertiesHelper::setPermissionBit(int bit, bool enabled) {
    if (!m_singleFile || !m_canEditPermissions || m_targetPath.isEmpty())
        return false;
    const int maskedBit = bit & 0777;
    if (maskedBit == 0)
        return false;

    struct stat st{};
    const QByteArray encoded = QFile::encodeName(m_targetPath);
    if (::lstat(encoded.constData(), &st) != 0)
        return false;

    mode_t nextMode = st.st_mode & 07777;
    if (enabled)
        nextMode |= static_cast<mode_t>(maskedBit);
    else
        nextMode &= ~static_cast<mode_t>(maskedBit);

    if (::chmod(encoded.constData(), nextMode) != 0)
        return false;

    refreshPermissionsFromStat();
    emit changed();
    return true;
}

bool PropertiesHelper::setExecutable(bool exec) {
    if (!m_singleFile || !m_canToggleExecutable || m_targetPath.isEmpty())
        return false;

    struct stat st{};
    const QByteArray encoded = QFile::encodeName(m_targetPath);
    if (::lstat(encoded.constData(), &st) != 0)
        return false;

    mode_t nextMode = st.st_mode & 07777;
    constexpr mode_t execBits = S_IXUSR | S_IXGRP | S_IXOTH;
    if (exec)
        nextMode |= execBits;
    else
        nextMode &= ~execBits;

    if (::chmod(encoded.constData(), nextMode) != 0)
        return false;

    refreshPermissionsFromStat();
    emit changed();
    return true;
}

void PropertiesHelper::calculateHashes() {
    if (!m_singleFile || m_isDir || m_isSymlink || m_targetPath.isEmpty())
        return;
    if (m_hashesLoading || m_hashesCalculated)
        return;

    const quint64 gen = ++m_hashGen;
    if (!m_cancelFlag)
        m_cancelFlag = std::make_shared<std::atomic_bool>(false);
    else
        m_cancelFlag->store(false);
    auto cancelFlag = m_cancelFlag;
    const QString path = m_targetPath;

    m_hashesLoading = true;
    m_hashesCalculated = false;
    m_sha256Hash.clear();
    m_md5Hash.clear();
    emit hashesChanged();

    QThreadPool::globalInstance()->start([this, path, cancelFlag, gen]() {
        QFile f(path);
        QString shaHex;
        QString md5Hex;
        bool ok = false;
        if (f.open(QIODevice::ReadOnly)) {
            QCryptographicHash sha(QCryptographicHash::Sha256);
            QCryptographicHash md5(QCryptographicHash::Md5);
            QByteArray buf(1024 * 1024, Qt::Uninitialized);
            ok = true;
            while (!f.atEnd()) {
                if (cancelFlag->load()) {
                    ok = false;
                    break;
                }
                const qint64 n = f.read(buf.data(), buf.size());
                if (n < 0) {
                    ok = false;
                    break;
                }
                if (n == 0)
                    break;
                const QByteArrayView view(buf.constData(), n);
                sha.addData(view);
                md5.addData(view);
            }
            if (ok && !cancelFlag->load()) {
                shaHex = QString::fromLatin1(sha.result().toHex());
                md5Hex = QString::fromLatin1(md5.result().toHex());
            } else {
                ok = false;
            }
        }
        QMetaObject::invokeMethod(this, [this, gen, ok, shaHex, md5Hex]() {
            if (gen != m_hashGen)
                return;
            m_hashesLoading = false;
            m_hashesCalculated = ok;
            m_sha256Hash = ok ? shaHex : QString();
            m_md5Hash = ok ? md5Hex : QString();
            emit hashesChanged();
        }, Qt::QueuedConnection);
    });
}

} // namespace nest::core
