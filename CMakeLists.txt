cmake_minimum_required(VERSION 3.24)

project(nest VERSION 1.2.0 LANGUAGES CXX)

option(NEST_INSTALL_OFFICIAL_PLUGINS "Install official example plugins during cmake --install" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    QuickShapes
    QuickEffects
    Multimedia
    DBus
    Concurrent
    Network
    Svg
    ShaderTools
)
find_package(Qt6 QUIET COMPONENTS Test)
find_package(KF6WindowSystem QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(TAGLIB QUIET taglib)
    pkg_check_modules(XCB QUIET xcb)
    pkg_check_modules(LIBARCHIVE QUIET libarchive)
    pkg_check_modules(MD4C QUIET md4c)
endif()

qt_standard_project_setup(REQUIRES 6.5)

set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml")

# 1. Nest.Blobs QML module (SDF organic shapes + compiled QSB shaders)
qt_add_qml_module(nest_blobs
    URI Nest.Blobs
    VERSION 1.0
    STATIC
    SOURCES
        src/blobs/blobgroup.hpp
        src/blobs/blobgroup.cpp
        src/blobs/blobshape.hpp
        src/blobs/blobshape.cpp
        src/blobs/blobrect.hpp
        src/blobs/blobrect.cpp
        src/blobs/blobinvertedrect.hpp
        src/blobs/blobinvertedrect.cpp
        src/blobs/blobmaterial.hpp
        src/blobs/blobmaterial.cpp
)

qt_add_shaders(nest_blobs "nest_blob_shaders"
    BATCHABLE OPTIMIZED NOHLSL NOMSL
    GLSL "300es,330"
    PREFIX "/"
    BASE "src/blobs"
    FILES
        src/blobs/shaders/blob.vert
        src/blobs/shaders/blob.frag
)

# 1b. Bundled M3Shapes QML module (Static C++ shape/morph library + shaders, no external QML deps)
set(_m3s_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/m3shapes")
qt_add_qml_module(m3shapes
    URI M3Shapes
    VERSION 1.0
    STATIC
    SOURCES
        ${_m3s_dir}/include/m3shapes/core/point.hpp
        ${_m3s_dir}/include/m3shapes/core/utils.hpp
        ${_m3s_dir}/include/m3shapes/core/cornerrounding.hpp
        ${_m3s_dir}/include/m3shapes/core/cubic.hpp
        ${_m3s_dir}/src/core/cubic.cpp
        ${_m3s_dir}/include/m3shapes/core/feature.hpp
        ${_m3s_dir}/src/core/feature.cpp
        ${_m3s_dir}/include/m3shapes/core/roundedpolygon.hpp
        ${_m3s_dir}/src/core/roundedpolygon.cpp
        ${_m3s_dir}/include/m3shapes/morph/floatmapping.hpp
        ${_m3s_dir}/src/morph/floatmapping.cpp
        ${_m3s_dir}/include/m3shapes/morph/polygonmeasure.hpp
        ${_m3s_dir}/src/morph/polygonmeasure.cpp
        ${_m3s_dir}/include/m3shapes/morph/featuremapping.hpp
        ${_m3s_dir}/src/morph/featuremapping.cpp
        ${_m3s_dir}/include/m3shapes/morph/morph.hpp
        ${_m3s_dir}/src/morph/morph.cpp
        ${_m3s_dir}/include/m3shapes/shapes/shapes.hpp
        ${_m3s_dir}/src/shapes/shapes.cpp
        ${_m3s_dir}/include/m3shapes/shapes/materialshapes.hpp
        ${_m3s_dir}/src/shapes/materialshapes.cpp
        ${_m3s_dir}/include/m3shapes/qml/materialshapeitem.hpp
        ${_m3s_dir}/src/qml/materialshapeitem.cpp
        ${_m3s_dir}/include/m3shapes/qml/smoothshapematerial.hpp
        ${_m3s_dir}/src/qml/smoothshapematerial.cpp
)
qt_add_shaders(m3shapes "m3shapes_shaders"
    BATCHABLE OPTIMIZED NOHLSL NOMSL
    GLSL "300es,330"
    PREFIX "/m3shapes"
    BASE "${_m3s_dir}/src"
    FILES
        ${_m3s_dir}/src/shaders/smoothshape.vert
        ${_m3s_dir}/src/shaders/smoothshape.frag
)
target_include_directories(m3shapes PUBLIC
    "${_m3s_dir}/include"
)
target_include_directories(m3shapes PRIVATE
    "${_m3s_dir}/include/m3shapes/qml"
)
target_link_libraries(m3shapes PUBLIC
    Qt6::Core
    Qt6::Quick
    Qt6::Qml
)

target_link_libraries(nest_blobs PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
)
target_include_directories(nest_blobs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/blobs"
)

# 2. Nest.Core QML module (Theme tokens, Colours, UI primitives, File engine)
qt_add_qml_module(nest_core
    URI Nest.Core
    VERSION 1.0
    STATIC
    SOURCES
        src/theme/fontbuilder.hpp
        src/theme/fontbuilder.cpp
        src/theme/tokens.hpp
        src/theme/tokens.cpp
        src/theme/m3color.hpp
        src/theme/m3color.cpp
        src/theme/colours.hpp
        src/theme/colours.cpp
        src/ui/buttonrow.hpp
        src/ui/buttonrow.cpp
        src/ui/wavyline.hpp
        src/ui/wavyline.cpp
        src/ui/linearindicatormanager.hpp
        src/ui/linearindicatormanager.cpp
        src/ui/circularindicatormanager.hpp
        src/ui/circularindicatormanager.cpp
        src/ui/loadingshape.hpp
        src/ui/loadingshape.cpp
        src/core/formatutils.hpp
        src/core/i18n.hpp
        src/core/i18n.cpp
        src/core/trashhelper.hpp
        src/core/trashhelper.cpp
        src/core/archivehelper.hpp
        src/core/archivehelper.cpp
        src/core/mpriscontroller.hpp
        src/core/mpriscontroller.cpp
        src/core/wmhelper.hpp
        src/core/wmhelper.cpp
        src/core/filemodel.hpp
        src/core/filemodel.cpp
        src/core/tabmodel.hpp
        src/core/tabmodel.cpp
        src/core/placesmodel.hpp
        src/core/placesmodel.cpp
        src/core/fileopsmanager.hpp
        src/core/fileopsmanager.cpp
        src/core/propertieshelper.hpp
        src/core/propertieshelper.cpp
        src/core/mimeapps.hpp
        src/core/mimeapps.cpp
        src/core/thumbnailprovider.hpp
        src/core/thumbnailprovider.cpp
        src/core/windowblur.hpp
        src/core/windowblur.cpp
        src/core/portalservice.hpp
        src/core/portalservice.cpp
        src/core/filemanager1service.hpp
        src/core/filemanager1service.cpp
        src/core/audiospectrum.hpp
        src/core/audiospectrum.cpp
        src/core/radialequalizeritem.hpp
        src/core/radialequalizeritem.cpp
        src/core/windowlaunchconfig.hpp
        src/core/windowlaunchconfig.cpp
        src/core/pluginprocess.hpp
        src/core/pluginprocess.cpp
        src/core/pluginmanager.hpp
        src/core/pluginmanager.cpp
        src/core/appcontroller.hpp
        src/core/appcontroller.cpp
        src/terminal/terminalemulator.hpp
        src/terminal/terminalemulator.cpp
        src/terminal/terminalview.hpp
        src/terminal/terminalview.cpp
)

qt_add_resources(nest_core "nest_i18n"
    PREFIX "/i18n"
    BASE "data/i18n"
    FILES
        data/i18n/cs.json
        data/i18n/de.json
        data/i18n/en.json
        data/i18n/es.json
        data/i18n/fr.json
        data/i18n/id.json
        data/i18n/it.json
        data/i18n/nl.json
        data/i18n/pl.json
        data/i18n/pt-br.json
        data/i18n/ru.json
        data/i18n/sv.json
        data/i18n/tr.json
        data/i18n/uk.json
        data/i18n/vi.json
)

target_link_libraries(nest_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Multimedia
    Qt6::DBus
    Qt6::Concurrent
    Qt6::Network
    Qt6::Svg
    util
)
if(KF6WindowSystem_FOUND)
    target_compile_definitions(nest_core PRIVATE NEST_HAS_KF6_WINDOWSYSTEM)
    target_link_libraries(nest_core PRIVATE KF6::WindowSystem)
endif()
if(XCB_FOUND)
    target_compile_definitions(nest_core PRIVATE NEST_HAS_XCB)
    target_include_directories(nest_core PRIVATE ${XCB_INCLUDE_DIRS})
    target_link_libraries(nest_core PRIVATE ${XCB_LIBRARIES})
endif()
if(TAGLIB_FOUND)
    target_compile_definitions(nest_core PRIVATE NEST_HAS_TAGLIB)
    target_include_directories(nest_core PRIVATE ${TAGLIB_INCLUDE_DIRS})
    target_link_libraries(nest_core PRIVATE ${TAGLIB_LIBRARIES})
endif()
if(LIBARCHIVE_FOUND)
    target_compile_definitions(nest_core PRIVATE NEST_HAS_LIBARCHIVE)
    target_include_directories(nest_core PRIVATE ${LIBARCHIVE_INCLUDE_DIRS})
    target_link_libraries(nest_core PRIVATE ${LIBARCHIVE_LIBRARIES})
endif()
target_include_directories(nest_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/theme"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/terminal"
)

# 3. Nest.Components QML module (Self-contained Material 3 Expressive components)
set(NEST_COMPONENT_QMLS
    qml/components/Anim.qml
    qml/components/CAnim.qml
    qml/components/AnchorAnim.qml
    qml/components/StyledRect.qml
    qml/components/StyledClippingRect.qml
    qml/components/StyledText.qml
    qml/components/MaterialIcon.qml
    qml/components/Elevation.qml
    qml/components/Mask.qml
    qml/components/StateLayer.qml
    qml/components/ConnectedRect.qml
    qml/components/SectionHeader.qml
    qml/components/CustomMouseArea.qml
    qml/components/BlobPopup.qml
    qml/components/ButtonBase.qml
    qml/components/IconButton.qml
    qml/components/TextButton.qml
    qml/components/IconTextButton.qml
    qml/components/SplitButton.qml
    qml/components/TextFieldBase.qml
    qml/components/SearchBar.qml
    qml/components/StyledTextField.qml
    qml/components/StyledSwitch.qml
    qml/components/StyledRadioButton.qml
    qml/components/StyledCheckbox.qml
    qml/components/StyledProgressBar.qml
    qml/components/StyledSlider.qml
    qml/components/StyledSpinBox.qml
    qml/components/CircularProgress.qml
    qml/components/CircularIndicator.qml
    qml/components/LoadingIndicator.qml
    qml/components/StyledScrollBar.qml
    qml/components/SmoothWheelHandler.qml
    qml/components/StyledFlickable.qml
    qml/components/StyledListView.qml
    qml/components/VerticalFadeFlickable.qml
    qml/components/VerticalFadeListView.qml
    qml/components/VerticalFadeGridView.qml
    qml/components/HorizontalFadeFlickable.qml
    qml/components/MenuItem.qml
    qml/components/Menu.qml
    qml/components/ContextMenu.qml
    qml/components/RowButton.qml
    qml/components/NavRow.qml
    qml/components/ItemList.qml
    qml/components/ListEditor.qml
    qml/components/CurrentItem.qml
    qml/components/InfoRow.qml
    qml/components/ToggleRow.qml
    qml/components/SelectRow.qml
    qml/components/StepperRow.qml
)

foreach(_qml ${NEST_COMPONENT_QMLS})
    get_filename_component(_name ${_qml} NAME)
    set_source_files_properties(${_qml} PROPERTIES QT_RESOURCE_ALIAS ${_name})
endforeach()

qt_add_qml_module(nest_components
    URI Nest.Components
    VERSION 1.0
    STATIC
    QML_FILES ${NEST_COMPONENT_QMLS}
)
target_link_libraries(nest_components PRIVATE
    nest_blobs
    nest_core
    m3shapes
)

# 4. Main nest executable & Nest.UI QML module
set(NEST_APP_QMLS
    qml/app/MainWindow.qml
    qml/app/Sidebar.qml
    qml/app/TabBar.qml
    qml/app/NavBar.qml
    qml/app/FolderView.qml
    qml/app/FileGridView.qml
    qml/app/FileListView.qml
    qml/app/MediaViewer.qml
    qml/app/VideoPlayerStage.qml
    qml/app/AudioStandaloneView.qml
    qml/app/TextViewer.qml
    qml/app/BuiltInTerminal.qml
    qml/app/BottomDock.qml
    qml/app/AudioPlayerBackend.qml
    qml/app/SettingsPage.qml
    qml/app/IconThemeSettingsPage.qml
    qml/app/PlacesSettingsPage.qml
    qml/app/ListColumnsSettingsPage.qml
    qml/app/ShortcutsSettingsPage.qml
    qml/app/PluginsSettingsPage.qml
    qml/app/PluginSettingsHost.qml
    qml/app/ConfirmDialog.qml
    qml/app/InputDialog.qml
    qml/app/ConflictDialog.qml
    qml/app/CompressDialog.qml
    qml/app/FormatDriveDialog.qml
    qml/app/WriteImageDialog.qml
    qml/app/BookmarkIconDialog.qml
    qml/app/PropertiesDialog.qml
    qml/app/OpenWithDialog.qml
)

foreach(_qml ${NEST_APP_QMLS})
    get_filename_component(_name ${_qml} NAME)
    set_source_files_properties(${_qml} PROPERTIES QT_RESOURCE_ALIAS ${_name})
endforeach()

qt_add_executable(nest
    src/main.cpp
)

qt_add_qml_module(nest
    URI Nest.UI
    VERSION 1.0
    QML_FILES ${NEST_APP_QMLS}
)

qt_add_resources(nest "nest_icons"
    PREFIX "/icons"
    BASE "data/icons"
    FILES data/icons/dev.nest.FileManager.svg
)

target_link_libraries(nest PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickShapes
    Qt6::QuickEffects
    Qt6::Multimedia
    Qt6::Svg
    nest_blobs
    nest_blobsplugin
    m3shapes
    m3shapesplugin
    nest_core
    nest_coreplugin
    nest_components
    nest_componentsplugin
)

# 5. Unit Tests
if(Qt6Test_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_core.cpp")
    enable_testing()
    set(NEST_TEST_SOURCES tests/test_core.cpp)
    set(NEST_TEST_INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/src/terminal")
    set(NEST_TEST_LIBS Qt6::Test Qt6::Network nest_core util)
    set(NEST_TEST_DEFS
        NEST_BUILD_PLUGINS_DIR="${CMAKE_BINARY_DIR}/plugins"
        NEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/markdown/src/markdownparser.cpp")
        list(APPEND NEST_TEST_SOURCES plugins/markdown/src/markdownparser.cpp)
        list(APPEND NEST_TEST_INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/plugins/markdown/src" ${MD4C_INCLUDE_DIRS})
        list(APPEND NEST_TEST_LIBS ${MD4C_LIBRARIES})
        list(APPEND NEST_TEST_DEFS NEST_HAVE_PLUGINS_SOURCE=1)
    endif()
    add_executable(nest_tests ${NEST_TEST_SOURCES})
    target_include_directories(nest_tests PRIVATE ${NEST_TEST_INCLUDES})
    target_compile_definitions(nest_tests PRIVATE ${NEST_TEST_DEFS})
    target_link_libraries(nest_tests PRIVATE ${NEST_TEST_LIBS})
    add_test(NAME core_tests COMMAND nest_tests)
endif()

# 6. Install rules
include(GNUInstallDirs)
configure_file(data/org.freedesktop.impl.portal.desktop.nest.service.in
    "${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.nest.service" @ONLY)
configure_file(data/org.freedesktop.FileManager1.service.in
    "${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.FileManager1.service" @ONLY)
configure_file(data/dev.nest.FileManager.desktop.in
    "${CMAKE_CURRENT_BINARY_DIR}/dev.nest.FileManager.desktop" @ONLY)

install(TARGETS nest RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/dev.nest.FileManager.desktop" DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/icons/dev.nest.FileManager.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES
    data/fonts/MaterialSymbolsRounded.ttf
    data/fonts/MaterialSymbolsRoundedFilled.ttf
    data/fonts/KittyTuneFlex.ttf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/nest/fonts)
install(DIRECTORY data/icon-theme/Nest DESTINATION ${CMAKE_INSTALL_DATADIR}/icons)
install(FILES data/nest.portal DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.nest.service"
    "${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.FileManager1.service"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/nest)

# 7. Official Plugins
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/terminal/CMakeLists.txt")
    add_subdirectory(plugins/terminal)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/markdown/CMakeLists.txt")
    add_subdirectory(plugins/markdown)
endif()
