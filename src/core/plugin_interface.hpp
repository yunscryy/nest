#pragma once

#include <qimage.h>
#include <qobject.h>
#include <qstring.h>
#include <qvariant.h>
#include <QtPlugin>

namespace nest::plugin {

inline constexpr int NEST_PLUGIN_API_VERSION = 1;

/**
 * Stable header-only ABI interface for native C++ plugins loaded via QPluginLoader.
 * Plugins must depend only on Qt6::Core, Qt6::Gui, Qt6::Qml (never static nest_core).
 */
class NestPluginInterface {
public:
    virtual ~NestPluginInterface() = default;

    [[nodiscard]] virtual int apiVersion() const = 0;
    [[nodiscard]] virtual QString pluginId() const = 0;

    virtual bool initialize(QObject* hostContext) = 0;
    virtual void shutdown() = 0;

    virtual void registerQmlTypes(const char* uri) { Q_UNUSED(uri); }
    [[nodiscard]] virtual QObject* createQmlObject(const QString& typeName, QObject* parent = nullptr) {
        Q_UNUSED(typeName);
        Q_UNUSED(parent);
        return nullptr;
    }

    [[nodiscard]] virtual QImage generateThumbnail(const QString& path, const QString& mimeType, int targetPx) {
        Q_UNUSED(path);
        Q_UNUSED(mimeType);
        Q_UNUSED(targetPx);
        return {};
    }

    [[nodiscard]] virtual QVariantList extractMetadata(const QString& path, const QString& mimeType) {
        Q_UNUSED(path);
        Q_UNUSED(mimeType);
        return {};
    }

    [[nodiscard]] virtual bool handlesUriScheme(const QString& scheme) const {
        Q_UNUSED(scheme);
        return false;
    }

    [[nodiscard]] virtual QVariantList listVirtualDirectory(const QString& uri, QString* errorOut) {
        Q_UNUSED(uri);
        Q_UNUSED(errorOut);
        return {};
    }
};

} // namespace nest::plugin

#define NestPluginInterface_iid "dev.nest.PluginInterface/1.0"
Q_DECLARE_INTERFACE(nest::plugin::NestPluginInterface, NestPluginInterface_iid)
