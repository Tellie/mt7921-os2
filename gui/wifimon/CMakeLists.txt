cmake_minimum_required(VERSION 3.16)
project(wifimon VERSION 0.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

add_executable(wifimon
    main.cpp
    mainwindow.cpp mainwindow.h
    wpactrl.cpp wpactrl.h
    drvstatus.cpp drvstatus.h
    trafficgraph.cpp trafficgraph.h
    icons.cpp icons.h
    deskmon.cpp deskmon.h
    systab.cpp systab.h
    bootdrive.cpp
    tools.cpp tools.h
    settings.cpp settings.h
    settingsdlg.cpp settingsdlg.h
    connmgr.cpp
    ui.cpp ui.h
)
target_link_libraries(wifimon PRIVATE Qt6::Widgets Qt6::Network)

# OS/2: link with libcx and a static libgcc (no extra gcc DLL needed)
if(OS2 OR CMAKE_SYSTEM_NAME STREQUAL "OS2")
    target_link_libraries(wifimon PRIVATE cx)
    target_link_options(wifimon PRIVATE -static-libgcc)
endif()
