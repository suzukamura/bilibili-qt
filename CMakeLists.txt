cmake_minimum_required(VERSION 3.16)

project(bili-qt VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Gui Widgets Network Multimedia)

qt_add_executable(bili-qt
    src/main.cpp
    src/Models.h
    src/Util.h
    src/Util.cpp
    src/BiliClient.h
    src/BiliClient.cpp
    src/ImageLoader.h
    src/ImageLoader.cpp
    src/LocalMediaProxy.h
    src/LocalMediaProxy.cpp
    src/VideoCard.h
    src/VideoCard.cpp
    src/ClickableSlider.h
    src/ClickableSlider.cpp
    src/VideoSurface.h
    src/VideoSurface.cpp
    src/Theme.h
    src/Theme.cpp
    src/QrCodeImage.h
    src/QrCodeImage.cpp
    src/FavoriteDialog.h
    src/FavoriteDialog.cpp
    src/LoginDialog.h
    src/LoginDialog.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    third_party/qrcodegen.cpp
)

target_include_directories(bili-qt PRIVATE src third_party)
target_link_libraries(bili-qt PRIVATE
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Multimedia
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(bili-qt PRIVATE -Wall -Wextra)
endif()

install(TARGETS bili-qt RUNTIME DESTINATION bin)
