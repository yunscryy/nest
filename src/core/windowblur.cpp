#include "windowblur.hpp"

#include <qguiapplication.h>
#include <qpainterpath.h>
#include <qpolygon.h>
#include <qregion.h>
#include <qwindow.h>

#ifdef NEST_HAS_KF6_WINDOWSYSTEM
#include <KWindowEffects>
#endif

#ifdef NEST_HAS_XCB
#include <xcb/xcb.h>
#include <array>
#include <cstring>
#endif

namespace nest::core {

namespace {

QRegion buildBlurRegion(const QWindow* window, int cornerRadius) {
    if (!window || cornerRadius <= 0 || window->width() <= 0 || window->height() <= 0)
        return {};

    QPainterPath path;
    const qreal w = static_cast<qreal>(window->width());
    const qreal h = static_cast<qreal>(window->height());
    const qreal r = qMin<qreal>(static_cast<qreal>(cornerRadius), qMin(w, h) * 0.5);
    path.addRoundedRect(QRectF(0.0, 0.0, w, h), r, r);
    return QRegion(path.toFillPolygon().toPolygon());
}

#ifdef NEST_HAS_XCB
void applyXcbBlur(QWindow* window, bool enabled, const QRegion& region) {
    if (!window)
        return;
    const auto* x11 = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    if (!x11)
        return;
    xcb_connection_t* conn = x11->connection();
    if (!conn)
        return;

    static constexpr const char kAtomName[] = "_KDE_NET_WM_BLUR_BEHIND_REGION";
    const xcb_intern_atom_cookie_t cookie =
        xcb_intern_atom(conn, 0, static_cast<uint16_t>(std::strlen(kAtomName)), kAtomName);
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(conn, cookie, nullptr);
    if (!reply)
        return;
    const xcb_atom_t atom = reply->atom;
    std::free(reply);
    if (atom == XCB_ATOM_NONE)
        return;

    const xcb_window_t wid = static_cast<xcb_window_t>(window->winId());
    if (!wid)
        return;

    if (!enabled) {
        xcb_delete_property(conn, wid, atom);
        xcb_flush(conn);
        return;
    }

    QList<quint32> data;
    if (!region.isEmpty()) {
        const qreal dpr = window->devicePixelRatio();
        data.reserve(region.rectCount() * 4);
        for (const QRect& r : region) {
            data.append(static_cast<quint32>(qRound(r.x() * dpr)));
            data.append(static_cast<quint32>(qRound(r.y() * dpr)));
            data.append(static_cast<quint32>(qRound(r.width() * dpr)));
            data.append(static_cast<quint32>(qRound(r.height() * dpr)));
        }
    } else {
        // Empty 0-element property means blur the entire window in KWin/Picom conventions
        data.clear();
    }

    xcb_change_property(conn, XCB_PROP_MODE_REPLACE, wid, atom, XCB_ATOM_CARDINAL, 32,
        static_cast<uint32_t>(data.size()), data.constData());
    xcb_flush(conn);
}
#endif

} // namespace

void applyWindowBlur(QWindow* window, bool enabled, int cornerRadius) {
    if (!window)
        return;

    const QRegion region = enabled ? buildBlurRegion(window, cornerRadius) : QRegion();

#ifdef NEST_HAS_KF6_WINDOWSYSTEM
    // Handles KDE/KWin Wayland (org_kde_kwin_blur / ext_background_effect_v1) and X11 compositors
    KWindowEffects::enableBlurBehind(window, enabled, region);
#endif

#ifdef NEST_HAS_XCB
    if (QGuiApplication::platformName() == QLatin1String("xcb"))
        applyXcbBlur(window, enabled, region);
#endif
}

} // namespace nest::core
