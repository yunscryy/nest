#pragma once

#include <qdatetime.h>
#include <qlocale.h>
#include <qstring.h>

#include "i18n.hpp"

namespace nest::core {

inline QString formatBytes(qint64 bytes) {
    if (bytes < 0)
        return QStringLiteral("—");

    const bool ru = I18n::instance()->isRussian();
    static constexpr const char* kUnitsEn[] = { "B", "KB", "MB", "GB", "TB", "PB" };
    static constexpr const char* kUnitsRu[] = { "Б", "КБ", "МБ", "ГБ", "ТБ", "ПБ" };

    double val = static_cast<double>(bytes);
    int unitIdx = 0;
    while (val >= 1024.0 && unitIdx < 5) {
        val /= 1024.0;
        ++unitIdx;
    }
    const QString unit = ru ? QString::fromUtf8(kUnitsRu[unitIdx]) : QLatin1String(kUnitsEn[unitIdx]);
    if (unitIdx == 0)
        return QStringLiteral("%1 %2").arg(bytes).arg(unit);

    const QString num = QString::number(val, 'f', 1);
    return QStringLiteral("%1 %2").arg(num, unit);
}

inline QString formatDateTime(const QDateTime& dt) {
    if (!dt.isValid())
        return QString();

    const bool ru = I18n::instance()->isRussian();
    const QDate today = QDate::currentDate();
    const QDate d = dt.date();
    if (d == today)
        return (ru ? QStringLiteral("Сегодня, %1") : QStringLiteral("Today, %1"))
            .arg(dt.toString(QStringLiteral("HH:mm")));
    if (d == today.addDays(-1))
        return (ru ? QStringLiteral("Вчера, %1") : QStringLiteral("Yesterday, %1"))
            .arg(dt.toString(QStringLiteral("HH:mm")));
    if (d.year() == today.year())
        return QLocale().toString(dt, QStringLiteral("d MMM, HH:mm"));
    return dt.toString(QStringLiteral("dd.MM.yyyy HH:mm"));
}

} // namespace nest::core
