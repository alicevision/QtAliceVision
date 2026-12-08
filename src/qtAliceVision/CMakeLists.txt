# Helpers shared by several viewers
set(COMMON_HEADERS
    Common/FloatTexture.hpp
)

# QML models of the AliceVision SfM data: scene, features, tracks and statistics
set(SFMDATA_HEADERS
    SfmData/MFeatures.hpp
    SfmData/MSfMData.hpp
    SfmData/MSfMDataStats.hpp
    SfmData/MTracks.hpp
    SfmData/MViewStats.hpp
)

# Panorama viewer: QML item assembling the views of a panorama
set(PANORAMAVIEWER_HEADERS
    PanoramaViewer/PanoramaViewer.hpp
)

# Phong image viewer: QML item shading an image with its normal map
set(PHONGIMAGEVIEWER_HEADERS
    PhongImageViewer/PhongImageViewer.hpp
)

# Features viewer: QML item drawing the features, matches and tracks of a view
set(FEATURESVIEWER_HEADERS
    FeaturesViewer/FeaturesViewer.hpp
    FeaturesViewer/Painter.hpp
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
        ${COMMON_HEADERS}
        ${SFMDATA_HEADERS}
        ${ASYNCLOADER_HEADERS}
        ${SYNCLOADER_HEADERS}
        ${FLOATIMAGEVIEWER_HEADERS}
        ${FEATURESVIEWER_HEADERS}
        ${PHONGIMAGEVIEWER_HEADERS}
        ${PANORAMAVIEWER_HEADERS}
        plugin.cpp
        Common/FloatTexture.cpp
        SfmData/MFeatures.cpp
        SfmData/MSfMData.cpp
        SfmData/MSfMDataStats.cpp
        SfmData/MTracks.cpp
        SfmData/MViewStats.cpp
        AsyncLoader/AsyncFetcher.cpp
        AsyncLoader/ImageCache.cpp
        AsyncLoader/SequenceCache.cpp
        SyncLoader/SingleImageLoader.cpp
        FloatImageViewer/FloatImageViewer.cpp
        FloatImageViewer/Surface.cpp
        FeaturesViewer/FeaturesViewer.cpp
        FeaturesViewer/Painter.cpp
        PhongImageViewer/PhongImageViewer.cpp
        PanoramaViewer/PanoramaViewer.cpp
)

# The generated type registration file includes the QML type headers by file name only
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/qtalicevisionplugin_qmltyperegistrations.cpp
    PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/FloatImageViewer;${CMAKE_CURRENT_SOURCE_DIR}/FeaturesViewer;${CMAKE_CURRENT_SOURCE_DIR}/SfmData;${CMAKE_CURRENT_SOURCE_DIR}/PhongImageViewer;${CMAKE_CURRENT_SOURCE_DIR}/PanoramaViewer"
)

# Project headers are included as <qtAliceVision/<Dir>/<File>.hpp>, matching the installed layout
target_include_directories(qtAliceVisionPlugin PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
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

# Shaders: BASE keeps the resource paths flat (:/shaders/FloatImageViewer.vert.qsb).
# HueGradient.frag is not used here: Meshroom's ColorHue.qml loads it.
qt_add_shaders(qtAliceVisionPlugin "qtAliceVisionPlugin_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    BASE shaders
    FILES
        shaders/FeaturesViewer.vert
        shaders/FeaturesViewer.frag
        shaders/FloatImageViewer.vert
        shaders/FloatImageViewer.frag
        shaders/PhongImageViewer.vert
        shaders/PhongImageViewer.frag
        shaders/HueGradient.frag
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

install(FILES ${COMMON_HEADERS}
    DESTINATION include/qtAliceVision/Common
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

install(FILES ${FEATURESVIEWER_HEADERS}
    DESTINATION include/qtAliceVision/FeaturesViewer
)

install(FILES ${SFMDATA_HEADERS}
    DESTINATION include/qtAliceVision/SfmData
)

install(FILES ${PHONGIMAGEVIEWER_HEADERS}
    DESTINATION include/qtAliceVision/PhongImageViewer
)

install(FILES ${PANORAMAVIEWER_HEADERS}
    DESTINATION include/qtAliceVision/PanoramaViewer
)
