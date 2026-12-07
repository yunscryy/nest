#include "wmhelper.hpp"

#include <qcoreapplication.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qpointer.h>
#include <qprocess.h>
#include <qstandardpaths.h>

#ifdef NEST_HAS_KF6_WINDOWSYSTEM
#include <KWindowSystem>
#endif

namespace nest::core {

bool WmHelper::isHyprland() {
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return true;
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("hyprland"));
}

bool WmHelper::isSway() {
    if (!qEnvironmentVariableIsEmpty("SWAYSOCK"))
        return true;
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("sway"));
}

bool WmHelper::isI3() {
    if (!qEnvironmentVariableIsEmpty("I3SOCK"))
        return true;
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("i3"));
}

bool WmHelper::isNiri() {
    if (!qEnvironmentVariableIsEmpty("NIRI_SOCKET"))
        return true;
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("niri"));
}

bool WmHelper::isTilingWm() {
    if (isHyprland() || isSway() || isI3() || isNiri())
        return true;
    if (!qEnvironmentVariableIsEmpty("BSPWM_SOCKET") || !qEnvironmentVariableIsEmpty("RIVER_DISPLAY"))
        return true;
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    static const QStringList kTilingHints = {
        QStringLiteral("bspwm"), QStringLiteral("river"), QStringLiteral("dwm"),
        QStringLiteral("awesome"), QStringLiteral("qtile"), QStringLiteral("xmonad"),
    };
    for (const QString& hint : kTilingHints) {
        if (desktop.contains(hint))
            return true;
    }
    return false;
}

void WmHelper::focusWindow(QWindow* window, qint64 pid) {
    if (window && qEnvironmentVariable("QT_QPA_PLATFORM") != QLatin1String("offscreen")) {
        if (!window->isVisible())
            window->show();
        window->raise();
        window->requestActivate();
    }
    if (pid <= 0 || qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen"))
        return;

    const QPointer<QWindow> winPtr(window);
    if (isHyprland()) {
        const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
        if (hyprctl.isEmpty())
            return;
        auto* proc = new QProcess(winPtr ? static_cast<QObject*>(winPtr.data()) : QCoreApplication::instance());
        QObject::connect(proc, &QProcess::finished, proc, [proc, hyprctl, pid](int code, QProcess::ExitStatus) {
            const QByteArray out = proc->readAllStandardOutput();
            proc->deleteLater();
            if (code != 0)
                return;
            const QJsonDocument doc = QJsonDocument::fromJson(out);
            const QJsonArray arr = doc.array();
            for (const QJsonValue& val : arr) {
                const QJsonObject obj = val.toObject();
                if (obj.value(QStringLiteral("pid")).toVariant().toLongLong() == pid) {
                    const QString addr = obj.value(QStringLiteral("address")).toString();
                    if (!addr.isEmpty()) {
                        QProcess::startDetached(hyprctl,
                            { QStringLiteral("dispatch"), QStringLiteral("focuswindow"),
                              QStringLiteral("address:") + addr });
                        return;
                    }
                }
            }
        });
        proc->start(hyprctl, { QStringLiteral("clients"), QStringLiteral("-j") });
        return;
    }

    if (isSway() || isI3()) {
        const QString msgExe = QStandardPaths::findExecutable(isSway() ? QStringLiteral("swaymsg") : QStringLiteral("i3-msg"));
        if (!msgExe.isEmpty())
            QProcess::startDetached(msgExe, { QStringLiteral("[pid=%1] focus").arg(pid) });
        return;
    }

    if (isNiri()) {
        const QString niri = QStandardPaths::findExecutable(QStringLiteral("niri"));
        if (niri.isEmpty())
            return;
        auto* proc = new QProcess(winPtr ? static_cast<QObject*>(winPtr.data()) : QCoreApplication::instance());
        QObject::connect(proc, &QProcess::finished, proc, [proc, niri, pid](int code, QProcess::ExitStatus) {
            const QByteArray out = proc->readAllStandardOutput();
            proc->deleteLater();
            if (code != 0)
                return;
            const QJsonDocument doc = QJsonDocument::fromJson(out);
            const QJsonArray arr = doc.array();
            for (const QJsonValue& val : arr) {
                const QJsonObject obj = val.toObject();
                if (obj.value(QStringLiteral("pid")).toVariant().toLongLong() == pid) {
                    const qint64 winId = obj.value(QStringLiteral("id")).toVariant().toLongLong();
                    if (winId > 0) {
                        QProcess::startDetached(niri,
                            { QStringLiteral("msg"), QStringLiteral("action"), QStringLiteral("focus-window"),
                              QStringLiteral("--id"), QString::number(winId) });
                        return;
                    }
                }
            }
        });
        proc->start(niri, { QStringLiteral("msg"), QStringLiteral("-j"), QStringLiteral("windows") });
    }
}

void WmHelper::applyFloatingCentered(QWindow* window, int width, int height, std::function<void()> onDone) {
    Q_UNUSED(window);
    Q_UNUSED(width);
    Q_UNUSED(height);
    if (onDone)
        onDone();
}

void WmHelper::setTransientParent(QWindow* window, const QString& parentHandle) {
#ifdef NEST_HAS_KF6_WINDOWSYSTEM
    if (!window || parentHandle.isEmpty())
        return;
    const QString trimmed = parentHandle.trimmed();
    if (trimmed.startsWith(QLatin1String("wayland:"))) {
        const QString token = trimmed.mid(8).trimmed();
        if (!token.isEmpty())
            KWindowSystem::setMainWindow(window, token);
    } else if (trimmed.startsWith(QLatin1String("x11:"))) {
        QString hex = trimmed.mid(4).trimmed();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex.remove(0, 2);
        bool ok = false;
        const qulonglong wid = hex.toULongLong(&ok, 16);
        if (ok && wid != 0)
            KWindowSystem::setMainWindow(window, static_cast<WId>(wid));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(parentHandle);
#endif
}

} // namespace nest::core
