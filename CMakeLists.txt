cmake_minimum_required(VERSION 3.20)

# Universal binary on macOS (Resolume 7.11+ runs natively on Apple Silicon and can only
# load plugins that contain an arm64 slice). Must be set before project().
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Slideshow VERSION 0.8.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FFGL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/ffgl)
if(NOT EXISTS ${FFGL_DIR}/source/lib/FFGLSDK.cpp)
    message(FATAL_ERROR "FFGL SDK não encontrado. Rode: git submodule update --init --recursive")
endif()

add_library(Slideshow MODULE
    src/Slideshow.cpp
    src/Slideshow.h
    src/ImageLoader.cpp
    src/ImageLoader.h
    src/GpuImage.cpp
    src/GpuImage.h
    src/FolderScanner.cpp
    src/FolderScanner.h
    src/FolderWatcher.cpp
    src/FolderWatcher.h
    src/Playlist.cpp
    src/Playlist.h
    src/FolderPicker.cpp
    src/FolderPicker.h
    src/StbImage.cpp
    ${FFGL_DIR}/source/lib/FFGLSDK.cpp
)

target_include_directories(Slideshow PRIVATE
    src
    ${FFGL_DIR}/source/lib
    external/stb
)

target_compile_definitions(Slideshow PRIVATE
    SLIDESHOW_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    SLIDESHOW_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    SLIDESHOW_VERSION_STRING="${PROJECT_VERSION}"
)

find_package(Threads REQUIRED)
target_link_libraries(Slideshow PRIVATE Threads::Threads)

if(WIN32)
    set(GLEW_DIR ${FFGL_DIR}/deps/glew-2.1.0)
    target_include_directories(Slideshow PRIVATE ${GLEW_DIR}/include)
    target_compile_definitions(Slideshow PRIVATE
        GLEW_STATIC WIN32 _WINDOWS _USRDLL NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_sources(Slideshow PRIVATE cmake/Slideshow.def src/FolderPicker_win.cpp)
    target_link_libraries(Slideshow PRIVATE ${GLEW_DIR}/lib/Release/x64/glew32s.lib opengl32 shell32 ole32)
    # Static CRT: the DLL does not depend on the VC++ redistributable being installed.
    set_property(TARGET Slideshow PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(Slideshow PRIVATE /W3 /utf-8)
elseif(APPLE)
    target_compile_definitions(Slideshow PRIVATE TARGET_OS_MAC=1 GL_SILENCE_DEPRECATION)
    target_sources(Slideshow PRIVATE src/FolderPicker_mac.mm)
    set_target_properties(Slideshow PROPERTIES
        BUNDLE TRUE
        BUNDLE_EXTENSION bundle
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER com.osamuelvieira.slideshow
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    )
    target_link_libraries(Slideshow PRIVATE
        "-framework OpenGL" "-framework Cocoa" "-framework Carbon")
    # Ad-hoc signature so that Apple Silicon is willing to load the bundle.
    add_custom_command(TARGET Slideshow POST_BUILD
        COMMAND codesign --force --sign - --deep $<TARGET_BUNDLE_DIR:Slideshow>
        COMMENT "Assinando Slideshow.bundle (ad-hoc)")
endif()

# `cmake --install build` copies the plugin into Resolume's Extra Effects folder.
if(WIN32)
    set(RESOLUME_EXTRA_EFFECTS "$ENV{USERPROFILE}/Documents/Resolume Arena/Extra Effects")
else()
    set(RESOLUME_EXTRA_EFFECTS "$ENV{HOME}/Documents/Resolume Arena/Extra Effects")
endif()
install(TARGETS Slideshow
    LIBRARY DESTINATION "${RESOLUME_EXTRA_EFFECTS}"
    BUNDLE DESTINATION "${RESOLUME_EXTRA_EFFECTS}")

# Unit tests for the platform-independent parts (no OpenGL needed): ctest --test-dir build
option(SLIDESHOW_BUILD_TESTS "Build unit tests" ON)
if(SLIDESHOW_BUILD_TESTS)
    enable_testing()
    add_executable(slideshow_tests tests/FolderScannerTests.cpp
        src/FolderScanner.cpp src/FolderWatcher.cpp src/Playlist.cpp)
    target_include_directories(slideshow_tests PRIVATE src)
    target_link_libraries(slideshow_tests PRIVATE Threads::Threads)
    if(MSVC)
        target_compile_options(slideshow_tests PRIVATE /utf-8)
    endif()
    add_test(NAME slideshow_tests COMMAND slideshow_tests)
endif()

# Headless render test (macOS only): see tests/render/RenderTest.mm
if(SLIDESHOW_BUILD_TESTS AND APPLE)
    add_executable(render_test tests/render/RenderTest.mm)
    target_include_directories(render_test PRIVATE ${FFGL_DIR}/source/lib)
    target_compile_options(render_test PRIVATE -Wno-deprecated-declarations)
    target_link_libraries(render_test PRIVATE "-framework OpenGL")
    add_dependencies(render_test Slideshow)
endif()
