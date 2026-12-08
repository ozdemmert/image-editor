cmake_minimum_required(VERSION 3.16)

project(ImagEditor VERSION 1.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# scripts/build-opencv.ps1 ile derlenen yerel OpenCV once aranir.
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_SOURCE_DIR}/deps/opencv")
set(OpenCV_STATIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql LinguistTools)
find_package(OpenCV REQUIRED COMPONENTS core imgproc)

qt_standard_project_setup()

set(SOURCES
    main.cpp
    mainwindow.cpp
    imageview.cpp
    imageprocessingservice.cpp
    appdatabase.cpp
    historydialog.cpp
    histogramview.cpp
)

set(HEADERS
    mainwindow.h
    imageview.h
    imageprocessingservice.h
    appdatabase.h
    historydialog.h
    histogramview.h
)

qt_add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS} resources.qrc)

# Turkce ceviri: derleme sirasinda .qm uretilir ve exe'ye gomulur (:/i18n/imageditor_tr.qm)
qt_add_translations(${PROJECT_NAME}
    TS_FILES translations/imageditor_tr.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -no-obsolete
)

target_compile_definitions(${PROJECT_NAME} PRIVATE APP_VERSION="${PROJECT_VERSION}")

if(WIN32)
    target_sources(${PROJECT_NAME} PRIVATE app.rc)   # .exe simgesi
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE ON)  # konsol penceresi acilmaz
endif()

target_include_directories(${PROJECT_NAME} PRIVATE ${OpenCV_INCLUDE_DIRS})

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::Sql
    ${OpenCV_LIBS}
)

if(MINGW)
    # Release'te hata ayiklama sembolleri atilir: daha kucuk exe.
    target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:-s>)
endif()
