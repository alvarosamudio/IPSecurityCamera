cmake_minimum_required(VERSION 3.19)

project(IPSecurityCamera
    VERSION 2026.12.21
    DESCRIPTION "Visor de cámaras IP MJPEG para Deepin (Qt6 + DTK6)"
    HOMEPAGE_URL "https://github.com/alvarosamudio/IPSecurityCamera"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)

set(APP_ID ipsecuritycamera)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Svg Network Multimedia LinguistTools)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Widget)

qt_standard_project_setup()
# qt_standard_project_setup() activa AUTOMOC/AUTOUIC pero no AUTORCC:
# sin esto resources.qrc (iconos y logo) no se incrusta en el ejecutable.
set(CMAKE_AUTORCC ON)

option(BUILD_TESTING "Compilar las pruebas unitarias" ON)

# --- Biblioteca interna (lógica sin interfaz, reutilizada por las pruebas) ---
add_library(ipcam_core STATIC
    src/camera/cameraconfig.h
    src/camera/cameraconfig.cpp
    src/camera/resolution.h
    src/camera/resolution.cpp
    src/camera/motiondetector.h
    src/camera/motiondetector.cpp
    src/camera/mjpegparser.h
    src/camera/mjpegparser.cpp
    src/camera/mjpegstream.h
    src/camera/mjpegstream.cpp
    src/camera/recorder.h
    src/camera/recorder.cpp
    src/camera/rtsprecorder.h
    src/camera/rtsprecorder.cpp
    src/onvif/onvifdiscovery.h
    src/onvif/onvifdiscovery.cpp
    src/onvif/onvifclient.h
    src/onvif/onvifclient.cpp
    src/onvif/ptzcontroller.h
    src/onvif/ptzcontroller.cpp
    src/vision/objectdetector.h
    src/vision/objectdetector.cpp
    src/vision/visionservice.h
    src/vision/visionservice.cpp
    src/telegram/telegramcommand.h
    src/telegram/telegramcommand.cpp
)
target_include_directories(ipcam_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ipcam_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network)
target_compile_definitions(ipcam_core PUBLIC
    QT_NO_CAST_FROM_ASCII
    QT_NO_URL_CAST_FROM_STRING
    QT_DISABLE_DEPRECATED_UP_TO=0x060000)

# --- Reconocimiento de personas y animales (opcional) ---
# Necesita ONNX Runtime (libonnxruntime-dev). Sin él la app compila igual,
# pero sólo detecta movimiento, sin distinguir qué lo produce.
find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
    PATH_SUFFIXES onnxruntime onnxruntime/core/session)
find_library(ONNXRUNTIME_LIBRARY NAMES onnxruntime)
if(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY)
    target_include_directories(ipcam_core PRIVATE ${ONNXRUNTIME_INCLUDE_DIR})
    target_link_libraries(ipcam_core PRIVATE ${ONNXRUNTIME_LIBRARY})
    target_compile_definitions(ipcam_core PRIVATE HAVE_ONNXRUNTIME)
    message(STATUS "Reconocimiento de objetos: activado (${ONNXRUNTIME_LIBRARY})")
else()
    message(STATUS "Reconocimiento de objetos: desactivado, falta libonnxruntime-dev")
endif()

# --- Aplicación ---
qt_add_executable(${APP_ID}
    src/main.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/appsettings.h
    src/appsettings.cpp
    src/dialogs/preferencesdialog.h
    src/dialogs/preferencesdialog.cpp
    src/dialogs/cameradialog.h
    src/dialogs/cameradialog.cpp
    src/widgets/iconbutton.h
    src/widgets/iconbutton.cpp
    src/widgets/svgicon.h
    src/widgets/svgicon.cpp
    src/widgets/videotile.h
    src/widgets/videotile.cpp
    src/widgets/videogrid.h
    src/widgets/videogrid.cpp
    src/widgets/fullscreenview.h
    src/widgets/fullscreenview.cpp
    src/widgets/videoview.h
    src/widgets/videoview.cpp
    src/widgets/ptzkeys.h
    src/widgets/ptzkeys.cpp
    src/widgets/ptzpad.h
    src/widgets/ptzpad.cpp
    src/telegram/telegrambot.h
    src/telegram/telegrambot.cpp
    resources/resources.qrc
)

target_compile_definitions(${APP_ID} PRIVATE
    APP_ID="${APP_ID}"
    APP_VERSION="${PROJECT_VERSION}"
    APP_HOMEPAGE="${PROJECT_HOMEPAGE_URL}")

target_link_libraries(${APP_ID} PRIVATE
    ipcam_core
    Qt6::Widgets
    Qt6::Svg
    Qt6::Multimedia
    Dtk6::Core
    Dtk6::Gui
    Dtk6::Widget)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ipcam_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(${APP_ID} PRIVATE -Wall -Wextra)
endif()

# --- Traducciones (embebidas en el ejecutable bajo :/i18n) ---
qt_add_translations(${APP_ID}
    TS_FILES translations/${APP_ID}_es.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -no-obsolete -locations none)

# --- Instalación ---
install(TARGETS ${APP_ID} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/${APP_ID}.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES resources/icons/ipsecuritycamera.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME ${APP_ID}.svg)
# La traducción va incrustada en el ejecutable, pero DTK la busca además
# aquí y, si no la encuentra, avisa por consola al arrancar.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}_es.qm
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${APP_ID}/translations
        OPTIONAL)
install(FILES resources/icons/ipsecuritycamera.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
        RENAME ${APP_ID}.png)

# --- Pruebas ---
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
