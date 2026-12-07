#pragma once

#include <qwindow.h>

#include <functional>

namespace nest::core {

class WmHelper {
public:
    static bool isTilingWm();
    static bool isHyprland();
    static bool isSway();
    static bool isI3();
    static bool isNiri();

    /// Asynchronously float, resize, and center a newly shown picker window on supported tiling WMs.
    static void applyFloatingCentered(QWindow* window, int width, int height, std::function<void()> onDone = {});
    /// Focus and raise an existing application window across compositors (switching workspace on Hyprland/Sway/Niri).
    static void focusWindow(QWindow* window, qint64 pid);
    /// Associate a dialog window with an external parent via XDG Foreign / X11 WId handle before showing.
    static void setTransientParent(QWindow* window, const QString& parentHandle);
};

} // namespace nest::core
