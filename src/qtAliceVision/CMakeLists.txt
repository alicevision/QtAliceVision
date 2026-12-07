# Headers installed for the projects that build on top of the plugin
set(PLUGIN_HEADERS
    AsyncFetcher.hpp
    FeaturesViewer.hpp
    FloatImageViewer.hpp
    FloatTexture.hpp
    ImageCache.hpp
    ImageServer.hpp
    MFeatures.hpp
    MSfMData.hpp
    MSfMDataStats.hpp
    MTracks.hpp
    MViewStats.hpp
    Painter.hpp
    PanoramaViewer.hpp
    PhongImageViewer.hpp
    SequenceCache.hpp
    SingleImageLoader.hpp
    Surface.hpp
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
        plugin.cpp
        AsyncFetcher.cpp
        FeaturesViewer.cpp
        FloatImageViewer.cpp
        FloatTexture.cpp
        ImageCache.cpp
        MFeatures.cpp
        MSfMData.cpp
        MSfMDataStats.cpp
        MTracks.cpp
        MViewStats.cpp
        Painter.cpp
        PanoramaViewer.cpp
        PhongImageViewer.cpp
        SequenceCache.cpp
        SingleImageLoader.cpp
        Surface.cpp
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
        FloatImageViewer.vert
        FloatImageViewer.frag
        FeaturesViewer.vert
        FeaturesViewer.frag
        PhongImageViewer.vert
        PhongImageViewer.frag
        ImageOverlay.frag
        AttributeItemDelegate.frag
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
