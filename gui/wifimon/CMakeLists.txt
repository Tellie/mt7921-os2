cmake_minimum_required(VERSION 3.16)
project(wifimon VERSION 0.1 LANGUAGES CXX)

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
)
target_link_libraries(wifimon PRIVATE Qt6::Widgets Qt6::Network)
