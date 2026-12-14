cmake_minimum_required(VERSION 3.21)
project(Lablee VERSION 0.1.23 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
  add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
  add_compile_options(/utf-8)
endif()

option(LABLEE_BUILD_TESTS "Build format round-trip tests" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Svg Network)

# Core library: model + dataset formats, no UI dependencies beyond QtGui types.
add_library(lablee_core STATIC
  src/core/Annotation.cpp
  src/core/FileUtil.cpp
  src/core/ImageCache.cpp
  src/core/ImageLoader.cpp
  src/core/JobRunner.cpp
  src/core/Thumbnails.cpp
  src/core/Project.cpp
  src/core/Validator.cpp
  src/formats/Formats.cpp
  src/formats/Rle.cpp
  src/aug/Augment.cpp)
target_include_directories(lablee_core PUBLIC src)
target_link_libraries(lablee_core PUBLIC Qt6::Core Qt6::Gui)

add_library(lablee_ai STATIC src/ai/ModelRunner.cpp)
target_link_libraries(lablee_ai PUBLIC lablee_core Qt6::Network)

add_library(lablee_ui STATIC
  src/ui/AugmentDialog.cpp
  src/ui/ImageListModel.cpp
  src/ui/JobDialog.cpp
  src/ui/ValidateDialog.cpp
  src/ui/Canvas.cpp
  src/ui/Hotkeys.cpp
  src/ui/MainWindow.cpp
  src/ui/ModelsDialog.cpp
  src/ui/Theme.cpp)
target_link_libraries(lablee_ui PUBLIC lablee_core lablee_ai Qt6::Widgets Qt6::Svg)

set(LABLEE_SOURCES src/main.cpp resources/lablee.qrc)

if(WIN32)
  list(APPEND LABLEE_SOURCES packaging/windows/lablee.rc)
endif()

add_executable(lablee ${LABLEE_SOURCES})
target_compile_definitions(lablee PRIVATE LABLEE_VERSION="${PROJECT_VERSION}")
target_link_libraries(lablee PRIVATE lablee_ui)

if(WIN32)
  set_target_properties(lablee PROPERTIES WIN32_EXECUTABLE ON)
elseif(APPLE)
  set(MACOSX_BUNDLE_ICON_FILE lablee.icns)
  set_source_files_properties(packaging/macos/lablee.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(lablee PRIVATE packaging/macos/lablee.icns)
  set_target_properties(lablee PROPERTIES
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME Lablee
    MACOSX_BUNDLE_GUI_IDENTIFIER io.lablee.Lablee
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

if(LABLEE_BUILD_TESTS)
  enable_testing()
  add_executable(test_formats tests/test_formats.cpp)
  target_link_libraries(test_formats PRIVATE lablee_core)
  add_test(NAME formats COMMAND test_formats)
  add_executable(test_aug tests/test_aug.cpp)
  target_link_libraries(test_aug PRIVATE lablee_core)
  add_test(NAME augment COMMAND test_aug)
  add_executable(test_projectbasics tests/test_projectbasics.cpp)
  target_link_libraries(test_projectbasics PRIVATE lablee_core)
  add_test(NAME projectbasics COMMAND test_projectbasics)
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME planning COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/github_setup.py --check)
  endif()
  add_executable(test_scale tests/test_scale.cpp)
  target_link_libraries(test_scale PRIVATE lablee_core)
  add_test(NAME scale COMMAND test_scale)
  add_executable(test_validate tests/test_validate.cpp)
  target_link_libraries(test_validate PRIVATE lablee_core)
  add_test(NAME validate COMMAND test_validate)
  add_executable(test_rle tests/test_rle.cpp)
  target_link_libraries(test_rle PRIVATE lablee_core)
  target_compile_definitions(test_rle PRIVATE LABLEE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME rle COMMAND test_rle)
  add_executable(test_consistency tests/test_consistency.cpp)
  target_link_libraries(test_consistency PRIVATE lablee_core)
  add_test(NAME consistency COMMAND test_consistency)
  add_executable(test_models tests/test_models.cpp)
  target_link_libraries(test_models PRIVATE lablee_ai)
  target_compile_definitions(test_models PRIVATE LABLEE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME models COMMAND test_models)
  find_package(Qt6 COMPONENTS Test)
  if(Qt6Test_FOUND)
    add_executable(test_ui tests/test_ui.cpp resources/lablee.qrc)
    target_link_libraries(test_ui PRIVATE lablee_ui Qt6::Test)
    add_test(NAME ui COMMAND test_ui)
    add_executable(test_imagelist tests/test_imagelist.cpp)
    target_link_libraries(test_imagelist PRIVATE lablee_ui Qt6::Test)
    add_test(NAME imagelist COMMAND test_imagelist)
    set_tests_properties(imagelist PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(ux_audit tests/ux_audit.cpp resources/lablee.qrc)
    target_link_libraries(ux_audit PRIVATE lablee_ui Qt6::Test)
    add_test(NAME ux COMMAND ux_audit)
    set_tests_properties(ux PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    set_tests_properties(ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endif()
endif()

# ---- install (used by the AppImage script and Linux packages) ----
include(GNUInstallDirs)
if(UNIX AND NOT APPLE)
  install(TARGETS lablee RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES packaging/linux/io.lablee.Lablee.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/linux/io.lablee.Lablee.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
  foreach(sz 16 24 32 48 64 128 256 512)
    install(FILES resources/icons/app/lablee-${sz}.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${sz}x${sz}/apps
            RENAME io.lablee.Lablee.png)
  endforeach()
elseif(WIN32)
  install(TARGETS lablee RUNTIME DESTINATION .)
endif()
