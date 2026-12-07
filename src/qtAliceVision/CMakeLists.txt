# Headers installed for the projects that build on top of the plugin
set(PLUGIN_HEADERS
    FeaturesViewer.hpp
    FloatTexture.hpp
    MFeatures.hpp
    MSfMData.hpp
    MSfMDataStats.hpp
    MTracks.hpp
    MViewStats.hpp
    Painter.hpp
    PanoramaViewer.hpp
    PhongImageViewer.hpp
)

# Float image viewer: QML item displaying float images on a deformable surface
set(FLOATIMAGEVIEWER_HEADERS
    FloatImageViewer/FloatImageViewer.hpp
    FloatImageViewer/Surface.hpp
)

# Asynchronous image loading: image server interface, image cache and its background fetcher
set(ASYNCLOADER_HEADERS
    AsyncLoader/AsyncFetcher.hpp
    AsyncLoader/ImageCache.hpp
    AsyncLoader/ImageServer.hpp
    AsyncLoader/SequenceCache.hpp
)

# Synchronous image loading: one image at a time, served through the same image server interface
set(SYNCLOADER_HEADERS
    SyncLoader/SingleImageLoader.hpp
)

# QML module "AliceVision": types are registered from their QML_ELEMENT declarations,
# plugin.cpp only adds the process-wide setup done when the plugin is loaded.
qt_add_qml_module(qtAliceVisionPlugin
    URI AliceVision
    VERSION 1.0
    PLUGIN_TARGET qtAliceVisionPlugin
    CLASS_NAME QtAliceVisionPlugin
    NO_GENERATE_PLUGIN_SOURCE
    NO_PLUGIN_OPTIONAL
    SOURCES
        ${PLUGIN_HEADERS}
        ${ASYNCLOADER_HEADERS}
        ${SYNCLOADER_HEADERS}
        ${FLOATIMAGEVIEWER_HEADERS}
        plugin.cpp
        AsyncLoader/AsyncFetcher.cpp
        AsyncLoader/ImageCache.cpp
        AsyncLoader/SequenceCache.cpp
        SyncLoader/SingleImageLoader.cpp
        FloatImageViewer/FloatImageViewer.cpp
        FloatImageViewer/Surface.cpp
        FeaturesViewer.cpp
        FloatTexture.cpp
        MFeatures.cpp
        MSfMData.cpp
        MSfMDataStats.cpp
        MTracks.cpp
        MViewStats.cpp
        Painter.cpp
        PanoramaViewer.cpp
        PhongImageViewer.cpp
)

# The generated type registration file includes the QML type headers by file name only
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/qtalicevisionplugin_qmltyperegistrations.cpp
    PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/FloatImageViewer"
)

if(MSVC)
    target_compile_options(qtAliceVisionPlugin PRIVATE /W4)
else()
    target_compile_options(qtAliceVisionPlugin PRIVATE -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wpedantic)
endif()

# RHI headers live in GuiPrivate
target_link_libraries(qtAliceVisionPlugin PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Qml
    Qt6::Quick
    Qt6::Charts
    aliceVision_feature
    aliceVision_sfmDataIO
    aliceVision_sfm
    aliceVision_system
    aliceVision_image
)

# Shaders
qt_add_shaders(qtAliceVisionPlugin "qtAliceVisionPlugin_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    FILES
        FeaturesViewer.vert
        FeaturesViewer.frag
        PhongImageViewer.vert
        PhongImageViewer.frag
        AttributeItemDelegate.frag
)

# BASE keeps the resource paths flat (:/shaders/FloatImageViewer.vert.qsb)
qt_add_shaders(qtAliceVisionPlugin "qtAliceVisionPlugin_floatImageViewer_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    BASE FloatImageViewer
    FILES
        FloatImageViewer/FloatImageViewer.vert
        FloatImageViewer/FloatImageViewer.frag
)

# Install the plugin shared library
install(TARGETS qtAliceVisionPlugin
    LIBRARY DESTINATION qml/AliceVision
    RUNTIME DESTINATION qml/AliceVision
)

# Install the generated qmldir and type description
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/qmldir"
    "${CMAKE_CURRENT_BINARY_DIR}/qtAliceVisionPlugin.qmltypes"
    DESTINATION qml/AliceVision
)

install(FILES ${PLUGIN_HEADERS}
    DESTINATION include/qtAliceVision
)

install(FILES ${ASYNCLOADER_HEADERS}
    DESTINATION include/qtAliceVision/AsyncLoader
)

install(FILES ${SYNCLOADER_HEADERS}
    DESTINATION include/qtAliceVision/SyncLoader
)

install(FILES ${FLOATIMAGEVIEWER_HEADERS}
    DESTINATION include/qtAliceVision/FloatImageViewer
)
