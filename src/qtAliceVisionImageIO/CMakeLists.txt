# Target srcs
set(PLUGIN_SOURCES
    plugin.cpp
    QtAliceVisionImageIOHandler.cpp
    )

set(PLUGIN_HEADERS
    plugin.hpp
    QtAliceVisionImageIOHandler.hpp
    )


# OpenImageIO dependency
find_package(OpenImageIO REQUIRED)


# Format keys of the plugin metadata, compiled into the plugin
set(PLUGIN_METADATA_FILE ${CMAKE_CURRENT_SOURCE_DIR}/QtAliceVisionImageIOPlugin.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PLUGIN_METADATA_FILE})
file(READ ${PLUGIN_METADATA_FILE} PLUGIN_METADATA)
string(JSON PLUGIN_KEY_COUNT LENGTH "${PLUGIN_METADATA}" Keys)
set(PLUGIN_KEYS "")
math(EXPR PLUGIN_LAST_KEY "${PLUGIN_KEY_COUNT} - 1")
foreach(PLUGIN_KEY_INDEX RANGE ${PLUGIN_LAST_KEY})
    string(JSON PLUGIN_KEY GET "${PLUGIN_METADATA}" Keys ${PLUGIN_KEY_INDEX})
    string(TOLOWER "${PLUGIN_KEY}" PLUGIN_KEY)
    string(APPEND PLUGIN_KEYS "    \"${PLUGIN_KEY}\",\n")
endforeach()
configure_file(QtAliceVisionImageIOPluginKeys.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/QtAliceVisionImageIOPluginKeys.hpp @ONLY)


# Target properties
add_library(qtAliceVisionImageIOPlugin SHARED ${PLUGIN_SOURCES} ${PLUGIN_HEADERS})

if(MSVC)
    target_compile_options(qtAliceVisionImageIOPlugin PUBLIC /W4)
else()
    target_compile_options(qtAliceVisionImageIOPlugin
        PUBLIC
        -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wpedantic
        )
endif()

target_include_directories(qtAliceVisionImageIOPlugin 
    PUBLIC 
    ${OPENIMAGEIO_INCLUDE_DIRS}
    PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    )

target_link_libraries(qtAliceVisionImageIOPlugin
    PUBLIC
    ${OPENIMAGEIO_LIBRARIES}
    aliceVision_image
    Qt6::Core
    Qt6::Gui
    )


# Install settings
install(TARGETS qtAliceVisionImageIOPlugin DESTINATION imageformats)
install(FILES ${PLUGIN_HEADERS} DESTINATION include/qtAliceVisionImageIO)
