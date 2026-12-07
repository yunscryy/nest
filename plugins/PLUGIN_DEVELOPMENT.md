# Nest Plugin Development Guide

Nest provides an extensible plugin system (`apiVersion: 1`) supporting declarative QML extensions as well as native C++/Qt6 shared-library plugins (`lib*.so`).

Plugins are discovered dynamically, managed in **Settings -> Plugins**, and can be installed as `.zip` archives directly through the UI or unpacked into one of the plugin search directories.

---

## 1. Architecture & Discovery

At startup, `PluginManager` scans the following directories in priority order (first occurrence of a plugin `id` wins):

1. `$XDG_CONFIG_HOME/nest/plugins` (usually `~/.config/nest/plugins/`) — user-installed plugins (writable)
2. `$XDG_DATA_HOME/nest/plugins` (usually `~/.local/share/nest/plugins/`)
3. `${APPDIR}/../plugins` or `${CMAKE_INSTALL_PREFIX}/lib/nest/plugins` — system-wide installed plugins
4. Build/development `plugins/` directory (when running from a build tree)

### Compatibility & Validation

Every `plugin.json` manifest **must** declare:

```json
{
  "apiVersion": 1
}
```

- Plugins whose `apiVersion` differs from `NEST_PLUGIN_API_VERSION` (`1`) fail validation and cannot be enabled.
- Native C++ plugins must also return `1` from `NestPluginInterface::apiVersion()` and return a `pluginId()` matching `manifest.id`.

### Lifecycle

- **Built-in / user toggle**: Stored in `~/.config/nest/settings.json` (`plugins.enabled` / `plugins.disabled`). Unless `defaultEnabled: true`, newly installed plugins start disabled until enabled by the user.
- **Native libraries**: Loaded via `QPluginLoader`, initialized with `initialize(hostContext)`, and optionally expose QML singletons/types under `qmlNamespace`.
- **QML reload**: Enabling or disabling a plugin immediately updates viewers, pages, sidebar places, context menu actions, shortcuts, and bottom panels without restarting Nest.

---

## 2. Directory Layout

```text
com.example.myplugin/
├── plugin.json                # Required manifest (root of plugin folder or single top-level folder inside .zip)
├── libnest_plugin_myplugin.so # Optional native C++ library (compiled against Qt6 Core/Gui/Qml)
├── assets/
│   ├── icon.svg
│   └── com.example.MyApp.desktop
├── i18n/
│   ├── en.json
│   └── ru.json
└── qml/
    ├── MyViewer.qml
    ├── MyViewerDock.qml
    ├── MyPage.qml
    ├── MyPanel.qml
    └── MySettings.qml
```

All relative file paths inside `plugin.json` are sandbox-validated and resolved relative to the plugin's own root directory (`..` escapes are rejected).

---

## 3. Manifest Reference (`plugin.json`)

```json
{
  "id": "com.example.myplugin",
  "apiVersion": 1,
  "name": "@plugin_name",
  "description": "@plugin_desc",
  "version": "1.0.0",
  "author": "Your Name",
  "homepage": "https://example.org",
  "icon": "assets/icon.svg",
  "defaultEnabled": false,
  "defaultLanguage": "en",
  "i18nDir": "i18n",
  "library": "libnest_plugin_myplugin.so",
  "qmlNamespace": "Nest.Plugin.MyPlugin",
  "settingsPage": "qml/MySettings.qml",
  "permissions": [
    "native_library",
    "override_builtin_viewers",
    "run_processes",
    "desktop_integration",
    "network"
  ],
  "settingsSchema": [],
  "contributes": {}
}
```

### Top-Level Fields

| Field | Type | Required | Description |
| :--- | :--- | :--- | :--- |
| `id` | `string` | Yes | Unique reverse-DNS identifier (e.g. `com.author.plugin`). |
| `apiVersion` | `int` | Yes | Must be `1`. |
| `name` | `string` | Yes | Display name or `@i18n_key`. |
| `description` | `string` | Recommended | Short description or `@i18n_key`. |
| `version` | `string` | Recommended | Semantic version string (e.g. `"1.0.0"`). |
| `author` | `string` | Recommended | Author name. |
| `homepage` | `string` | No | Project URL. |
| `icon` | `string` | No | Material Symbols ligature name (e.g. `"article"`) or relative path to an SVG/PNG icon inside the plugin. |
| `defaultEnabled` | `bool` | No | `false` by default; `true` only for pre-bundled system plugins. |
| `defaultLanguage` | `string` | No | Fallback language code (default `"en"`). |
| `i18nDir` | `string` | No | Relative path to JSON translation files (default `"i18n"`). |
| `library` | `string` | No | Relative path to a native Qt `QPluginLoader` `.so`. |
| `qmlNamespace` | `string` | No | QML import URI registered by the native plugin's `registerQmlTypes()`. |
| `settingsPage` | `string` | No | Relative path to a custom QML settings page displayed in **Settings -> Plugins -> Configure**. |
| `settingsSchema` | `array` | No | Declarative settings schema (used when `settingsPage` is omitted or alongside it). |
| `permissions` | `array` | Recommended | Explicit permission declarations (`native_library`, `override_builtin_viewers`, `override_terminal`, `run_processes`, `desktop_integration`, `network`). |
| `desktopApp` | `object` | No | Optional `.desktop` launcher metadata for standalone desktop app integration (`id`, `name`, `comment`, `binName`, `desktopFile`, `iconName`, `iconSource`, `pageId`, `categories`, `keywords`). |
| `contributes` | `object` | Yes | Extension points registered by the plugin. |

---

## 4. Extension Points (`contributes`)

### 4.1. Custom File Viewers (`contributes.viewers`)

Open matching files inside Nest tabs, balanced windows, or standalone windows:

```json
"viewers": [
  {
    "id": "markdown",
    "name": "@viewer_name",
    "description": "@viewer_desc",
    "icon": "article",
    "extensions": ["md", "markdown"],
    "mimeTypes": ["text/markdown", "text/x-markdown"],
    "priority": 50,
    "overrideBuiltin": true,
    "qml": "qml/MarkdownViewer.qml",
    "dockQml": "qml/MarkdownDock.qml"
  }
]
```

- `priority` (`int`): Higher priority wins when multiple viewers match a file.
- `overrideBuiltin` (`bool`): Allows overriding built-in Nest viewers (text, image, video, audio) when set `true`.

#### Viewer QML Contract

When Nest instantiates your viewer component, `MainWindow.qml` injects matching properties if declared on the root item:

```qml
Item {
    id: root
    property var pluginApi: null
    property bool standalone: false
    property bool showBackButton: true
    property real topRightReserve: 0

    signal closed()

    function openFile(filePath) { /* Load filePath */ }
    function saveState() { return { filePath: currentPath }; }
    function restoreState(state) { /* Restore tab/window handoff state */ }
    function canClose() { return true; } // Return false to guard unsaved changes
}
```

> [!TIP]
> Observe `topRightReserve` on any top-right header controls in fullscreen/overlay/borderless chrome when the tab bar is hidden (`rootContainer.tabBarShown === false`), and hide internal back buttons when `!root.showBackButton || root.standalone || AppController.windowMode === "multi"`.

---

### 4.2. Custom Pages (`contributes.pages`)

Add navigable application views accessible via `plugin://<pluginId>/<pageId>?param=value`:

```json
"pages": [
  {
    "id": "terminal",
    "name": "@page_title",
    "icon": "terminal",
    "qml": "qml/TerminalPage.qml",
    "dockQml": "qml/TerminalDock.qml",
    "surfaceMode": "tab",
    "showNavBar": false,
    "showTabBar": true,
    "showSidebar": true
  }
]
```

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `id` | `string` | Required | Unique page ID within the plugin. |
| `name` | `string` | Required | Tab title / label (`@key` supported). |
| `icon` | `string` | `""` | Material symbol name or relative icon path. |
| `qml` | `string` | Required | Relative path to root QML `Component`. |
| `dockQml` | `string` | `""` | Optional compact toolbar / dock QML shown alongside the page or bottom dock. |
| `surfaceMode` | `string` | `"tab"` | `"tab"` opens inside a browser tab (default); `"overlay"` opens in the current host overlay stage; `"standalone"` launches a standalone Nest window in balanced/multi mode. |
| `showNavBar` | `bool` | `false` | Whether the folder breadcrumb navigation bar stays visible while this page is active. |
| `showTabBar` | `bool` | `true` | Whether the top tab bar remains visible when this page is active (`false` hides tabs cleanly for full-bleed plugin tabs). |
| `showSidebar` | `bool` | Inherits `showNavBar` | Controls sidebar visibility when opening the page. |

#### Page QML Contract

```qml
Item {
    id: root
    property var pluginApi: null
    property bool standalone: false
    property bool showBackButton: true
    property real topRightReserve: 0

    signal closed()

    function openPage(params) {
        // params holds parsed URI query keys, e.g. params.cwd
    }
    function saveState() { return { /* ... */ }; }
    function restoreState(state) { /* ... */ }
    function canClose() { return true; }
}
```

---

### 4.3. Persistent Bottom Panels (`contributes.bottomPanels`)

Inject compact status strips or widgets inside Nest's bottom dock stack:

```json
"bottomPanels": [
  {
    "id": "status_bar",
    "qml": "qml/StatusPanel.qml",
    "position": "aboveMusic",
    "fullscreenVisible": false
  }
]
```

- `position`: `"aboveMusic"` (default) or `"belowMusic"`.
- `fullscreenVisible`: `true` keeps the panel visible during fullscreen media/viewer stages.

---

### 4.4. Context Menu Items (`contributes.contextMenuItems`)

Add entries to file/folder/blank-space right-click menus:

```json
"contextMenuItems": [
  {
    "id": "open_in_tool",
    "label": "@ctx_open_tool",
    "icon": "terminal",
    "targets": ["folder", "background"],
    "extensions": [],
    "singleOnly": true,
    "actionType": "openPage",
    "pageId": "terminal",
    "paramName": "cwd"
  }
]
```

- `targets`: subset of `"file"`, `"folder"`, `"background"`, `"multi"`.
- `extensions`: optional lowercase extension filter without leading dot (empty = any).
- `actionType`:
  - `"openPage"` — opens `contributes.pages[pageId]` with query parameter `paramName` set to the selected path (or current directory on `"background"`).
  - `"openViewer"` — opens `contributes.viewers[viewerId]` for the selected file.
  - `"runTool"` — invokes `contributes.externalTools[toolId]`.

---

### 4.5. Keyboard Shortcuts (`contributes.shortcuts`)

```json
"shortcuts": [
  {
    "id": "shortcut_open_terminal",
    "sequence": "F4",
    "scope": "folder",
    "actionType": "openPage",
    "pageId": "terminal"
  }
]
```

Users can inspect and rebind registered plugin shortcuts under **Settings -> Shortcuts**.

---

### 4.6. Sidebar Places (`contributes.places`)

```json
"places": [
  {
    "id": "notes_root",
    "label": "@place_notes",
    "icon": "note",
    "actionType": "openPage",
    "pageId": "notes"
  }
]
```

`actionType` supports `"openPage"` (opening a plugin page) or `"navigate"` (navigating directly to a URI/path via `targetUri`).

---

### 4.7. External Tools & Terminal Provider

```json
"externalTools": [
  {
    "id": "git_gui",
    "name": "@tool_git_gui",
    "icon": "code",
    "command": "git",
    "args": ["gui"],
    "extensions": [],
    "mimeTypes": []
  }
],
"terminalProvider": {
  "pageId": "terminal",
  "modeSettingKey": "displayMode"
}
```

When `terminalProvider` is defined, Nest replaces its built-in fallback "Open in Terminal" action with your plugin's page/window mode (`inline` vs external).

---

## 5. `pluginApi` Reference (Injected in QML)

Every viewer and page with `property var pluginApi: null` receives a host-scoped bridge object exposing safe Nest actions:

### Window & State
- `pluginApi.pluginId` -> `string`
- `pluginApi.isStandalone()` -> `bool`
- `pluginApi.showBackButton()` -> `bool`
- `pluginApi.windowMode()` -> `"single" | "balanced" | "multi"`
- `pluginApi.hasOtherExplorer()` -> `bool`

### Navigation, Tabs & Viewers
- `pluginApi.activePath()` -> `string` (current tab directory path or URI)
- `pluginApi.selectedPaths()` -> `string[]`
- `pluginApi.navigate(path)` — navigates the active tab (respecting `canClose()` guards)
- `pluginApi.openTab(pathOrPluginUri)` — opens a new active tab
- `pluginApi.revealFile(path)` — navigates to parent folder and highlights the file
- `pluginApi.openPluginPage(pluginIdOrNull, pageId, params)` — opens a plugin page respecting `surfaceMode`
- `pluginApi.openViewer(viewerKey, filePath)` — opens a registered viewer (`"<pluginId>:<viewerId>"`)
- `pluginApi.setTabTitle(title)` — updates current tab and plugin page header title
- `pluginApi.closeViewer()` / `pluginApi.closePage()`
- `pluginApi.detachViewer()` / `pluginApi.detachPage()`
- `pluginApi.moveViewerToMain()` / `pluginApi.movePageToMain()`
- `pluginApi.toggleViewerStandalone()` / `pluginApi.togglePageStandalone()`

### UI Prompts, Menus & Clipboard
- `pluginApi.showToast(message)`
- `pluginApi.confirm(title, body, acceptLabel, destructive, callback)`
- `pluginApi.prompt(title, subtitle, defaultValue, acceptLabel, callback)`
- `pluginApi.showContextMenu(winX, winY, items, subIndex)`
- `pluginApi.openFileMenu(filePath, winX, winY)` — opens Nest's native file context menu for a file
- `pluginApi.openWith(paths)` / `pluginApi.showProperties(paths)`
- `pluginApi.copyToClipboard(paths, isCut)`
- `pluginApi.copyText(text, optionalToast)`

### Files & Processes
- `pluginApi.readTextFile(path)` -> `string`
- `pluginApi.writeTextFile(path, content)` -> `bool`
- `pluginApi.fileExists(path)` -> `bool`
- `pluginApi.parentDir(path)` -> `string`
- `pluginApi.homePath()` -> `string`
- `pluginApi.openUrlExternal(url)`
- `pluginApi.trashFiles(paths)` / `pluginApi.deleteFiles(paths)`
- `pluginApi.runProcess(program, args, cwd, env)` -> `int` requestId (requires `run_processes` permission)
- `pluginApi.cancelProcess(requestId)`

### Settings & Translations
- `pluginApi.getSetting(key, defaultValue)`
- `pluginApi.setSetting(key, value)`
- `pluginApi.tr(key, fallback)`
- `pluginApi.arg1(key, arg1)` / `pluginApi.arg2(key, arg1, arg2)`
- `pluginApi.hostTr(key)` / `pluginApi.hostTrArg1(key, arg1)` (for reusing Nest core translations)

---

## 6. Styling with Material 3 Expressive (`Nest.UI`)

QML plugins should match Nest's dynamic wallpaper-extracted Material 3 palette by importing `Nest.UI`:

```qml
import QtQuick
import QtQuick.Controls
import Nest.UI

Item {
    // Active color palette: Theme.surface, Theme.surfaceContainer,
    // Theme.surfaceContainerHigh, Theme.onSurface, Theme.onSurfaceVariant,
    // Theme.primary, Theme.onPrimary, Theme.primaryContainer,
    // Theme.onPrimaryContainer, Theme.outlineVariant, Theme.error, etc.

    Rectangle {
        color: Theme.surfaceContainer
        radius: Tokens.radius.large
    }

    IconButton { /* Built-in Nest M3E controls: PillButton, IconButton, ToggleRow, StepperRow, DropdownRow, SliderRow */ }
}
```

Use `MaterialSymbol` for monochrome vector icons cleanly tinted to `Theme.onSurface` / `Theme.primary`.

---

## 7. Localization (`i18n/`)

Any manifest string starting with `@` (e.g. `"@plugin_name"`) or any `pluginApi.tr("key")` lookup resolves against `<pluginDir>/i18n/<lang>.json`:

- Fallback order: exact host locale (e.g. `pt-br`) -> base language (`pt`) -> `manifest.defaultLanguage` -> `"en"`.
- Positional arguments (`%1`, `%2`) work seamlessly with `pluginApi.arg1(key, a1)` and `pluginApi.arg2(key, a1, a2)`.

```json
{
  "plugin_name": "Markdown Preview",
  "plugin_desc": "Rich CommonMark/GFM preview and reader",
  "status_lines": "%1 lines"
}
```

---

## 8. Plugin Settings (`settingsSchema` vs `settingsPage`)

### Declarative Schema (No QML Required)

```json
"settingsSchema": [
  {
    "key": "fontSize",
    "type": "int",
    "default": 14,
    "min": 10,
    "max": 32,
    "label": "@setting_font_size",
    "description": "@setting_font_size_desc"
  },
  {
    "key": "wordWrap",
    "type": "bool",
    "default": true,
    "label": "@setting_word_wrap"
  },
  {
    "key": "theme",
    "type": "enum",
    "default": "auto",
    "options": ["auto", "light", "dark"],
    "label": "@setting_theme"
  }
]
```

Supported types: `"bool"`, `"int"`, `"string"`, `"enum"`. Values persist per plugin in `~/.config/nest/plugins/<pluginId>.json`.

### Custom QML Settings Page

Set `"settingsPage": "qml/MySettings.qml"` to render a custom page inside Nest's Settings stack. Nest injects `pluginId` and calls `PluginManager.getSetting` / `PluginManager.setSetting`.

---

## 9. Native C++ Plugins (`NestPluginInterface`)

For performance-critical code (parsers, PTY terminals, custom thumbnails, virtual filesystems), implement `nest::plugin::NestPluginInterface` defined in `src/core/plugin_interface.hpp`:

```cpp
#pragma once
#include <nest/plugin_interface.hpp>

class MyPlugin final : public QObject, public nest::plugin::NestPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID NestPluginInterface_iid)
    Q_INTERFACES(nest::plugin::NestPluginInterface)

public:
    int apiVersion() const override { return nest::plugin::NEST_PLUGIN_API_VERSION; }
    QString pluginId() const override { return QStringLiteral("com.example.myplugin"); }

    bool initialize(QObject* hostContext) override {
        Q_UNUSED(hostContext);
        return true;
    }
    void shutdown() override {}

    void registerQmlTypes(const char* uri) override {
        qmlRegisterType<MyBackendObject>(uri, 1, 0, "MyBackendObject");
    }

    QImage generateThumbnail(const QString& path, const QString& mimeType, int targetPx) override {
        Q_UNUSED(path); Q_UNUSED(mimeType); Q_UNUSED(targetPx);
        return {};
    }

    QVariantList extractMetadata(const QString& path, const QString& mimeType) override {
        Q_UNUSED(path); Q_UNUSED(mimeType);
        return {}; // [{ "label": "...", "value": "..." }]
    }
};
```

> [!IMPORTANT]
> **ABI isolation**: Link native plugin `.so` targets **only** against `Qt6::Core`, `Qt6::Gui`, `Qt6::Qml` (and third-party system libraries you use). **Never** link against `nest_core` or duplicate static singletons from the host binary.

---

## 10. Packaging & Distribution

1. Ensure `plugin.json` is either at the archive root or inside a single top-level directory (`com.example.myplugin/plugin.json`).
2. Strip debug symbols from any `.so` (`strip --strip-unneeded libnest_plugin_*.so`).
3. Create a `.zip` package:

```bash
zip -r com.example.myplugin-1.0.0.zip com.example.myplugin/ -x "*/build/*" "*.git*"
```

Users install packages via **Settings -> Plugins -> Install from ZIP**. Nest validates `plugin.json`, checks `apiVersion`, extracts the plugin safely into `~/.config/nest/plugins/<id>/`, and makes it ready to enable immediately.
