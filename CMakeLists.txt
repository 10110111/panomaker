cmake_minimum_required(VERSION 3.10.0)
project(PanoMaker VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(${CMAKE_CXX_COMPILER_ID} MATCHES "GNU|Clang")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror=return-type -Wall -Wextra")
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
find_package(Qt5 5.12 REQUIRED Core OpenGL)

find_package(NLopt REQUIRED)

add_executable(panomaker
                panomaker.cpp
                ControlPointList.cpp
                DockScrollArea.cpp
                ImageCanvas.cpp
                ToolsWidget.cpp
                Manipulator.cpp
                MainWindow.cpp
                FileList.cpp
              )
target_link_libraries(panomaker Qt5::Core Qt5::OpenGL GL ${NLOPT_LIBRARIES})
