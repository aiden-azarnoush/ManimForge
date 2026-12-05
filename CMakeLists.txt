cmake_minimum_required(VERSION 3.16)

project(ManimForge VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia)

set(SOURCES
    src/main.cpp
    src/model/Project.cpp
    src/model/Evaluator.cpp
    src/codegen/ManimGenerator.cpp
    src/audio/AudioEngine.cpp
    src/render/RenderRunner.cpp
    src/ui/MainWindow.cpp
    src/ui/CanvasView.cpp
    src/ui/TimelineWidget.cpp
    src/ui/InspectorPanel.cpp
    src/ui/SettingsDialog.cpp
)

set(HEADERS
    src/model/Project.h
    src/model/Evaluator.h
    src/codegen/ManimGenerator.h
    src/audio/AudioEngine.h
    src/render/RenderRunner.h
    src/ui/MainWindow.h
    src/ui/CanvasView.h
    src/ui/TimelineWidget.h
    src/ui/InspectorPanel.h
    src/ui/SettingsDialog.h
)

add_executable(ManimForge ${SOURCES} ${HEADERS} resources/resources.qrc)
target_compile_definitions(ManimForge PRIVATE MANIMFORGE_VERSION="${PROJECT_VERSION}")

target_include_directories(ManimForge PRIVATE src)
target_link_libraries(ManimForge PRIVATE Qt6::Widgets Qt6::Multimedia)

set_target_properties(ManimForge PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "ManimForge"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.aiden-azarnoush.manimforge"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)

# Small command-line tool that turns a .mforge project into a Manim script.
# Handy for scripting, CI, and testing the generator without the GUI.
add_executable(mforge-export
    src/tools/mforge_export.cpp
    src/model/Project.cpp
    src/codegen/ManimGenerator.cpp
)
target_include_directories(mforge-export PRIVATE src)
target_link_libraries(mforge-export PRIVATE Qt6::Gui)

install(TARGETS ManimForge mforge-export
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)
