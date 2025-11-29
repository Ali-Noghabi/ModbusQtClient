cmake_minimum_required(VERSION 3.16)

project(testModbusClient LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 REQUIRED COMPONENTS Core SerialBus)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core SerialBus)

set(SOURCES
    main.cpp
    modbusconnection.cpp
    modbusnode.cpp
    dataprocessor.cpp
)

set(HEADERS
    modbusregisterconfig.h
    modbusconnection.h
    modbusnode.h
    dataprocessor.h
)

add_executable(testModbusClient
    ${SOURCES}
    ${HEADERS}
)

target_link_libraries(testModbusClient Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::SerialBus)

include(GNUInstallDirs)
install(TARGETS testModbusClient
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
