#pragma once

class QWindow;

namespace nest::core {

/// Enables or disables compositor background blur behind @p window, optionally clipped to a rounded rectangle.
void applyWindowBlur(QWindow* window, bool enabled, int cornerRadius);

} // namespace nest::core
