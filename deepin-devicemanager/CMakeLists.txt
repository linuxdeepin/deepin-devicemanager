# Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd.
#
# Author:     V4fr3e <V4fr3e@deepin.io>
#
# Maintainer: V4fr3e <liujinli@uniontech.com>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

cmake_minimum_required(VERSION 3.7)

if (NOT DEFINED VERSION)
    set(VERSION 5.5.10.1)
endif ()


#common resource names
set(APP_RES_DIR "assets")
set(APP_BIN_NAME "deepin-devicemanager")
set(APP_TRANS_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/translate_generation.sh")
set(APP_DESKTOP "${APP_RES_DIR}/deepin-devicemanager.desktop")
set(APP_QRC "${APP_RES_DIR}/appimage.qrc")
set(APP_ICON_FILE "${APP_RES_DIR}/icons/deepin/builtin/deepin-devicemanager.svg")
set(APP_AUTHENTICATION "${APP_RES_DIR}/com.deepin.deepin-devicemanager.policy")
project(${APP_BIN_NAME})

set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wl,--as-needed -fPIE -fstack-protector-strong -D_FORTIFY_SOURCE=2 -z noexecstack -pie -fPIC -z lazy")
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -pie")

if(${QT_VERSION_MAJOR} EQUAL 6)
    add_definitions(-DDISABLE_DRIVER)
    message(STATUS "DISABLE_DRIVER macro added for Qt6 build")
else()
    message(STATUS "DISABLE_DRIVER macro NOT added for Qt5 build")
endif()

option (PERF_ON "Use provided math implementation" ON)

if (${CMAKE_SYSTEM_PROCESSOR} MATCHES "sw_64")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mieee")
endif ()

#compile flags
if (CMAKE_BUILD_TYPE MATCHES Debug)
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g -Wall -Wextra")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g -Wall -Wextra")

  # Enable Qt builtin debug mode
  add_definitions("-DQT_MESSAGELOGCONTEXT")
else()
  # -Wl, -O2 Enable linker optimizations
  # -Wl, --gc-sections Remove unused code resulting from -fdsta-sections and
  # -ffunction-sections
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -O2 -Wl,-O1 -Wl,--gc-sections")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -O2 -Wl,-O1 -Wl,--gc-sections")
endif()

#Generate the qm file
execute_process(COMMAND bash ${APP_TRANS_SCRIPT} ${QT_VERSION_MAJOR} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/")
configure_file(src/environments.h.in environments.h @ONLY)
configure_file(src/config.h.in config.h @ONLY)

# include dir
MACRO(SUBDIRLIST result curdir)
  FILE(GLOB children RELATIVE ${curdir} ${curdir}/*)
  SET(dirlist "")
  FOREACH(child ${children})
    IF(IS_DIRECTORY ${curdir}/${child})
      LIST(APPEND dirlist ${child})
    ENDIF()
  ENDFOREACH()
  SET(${result} ${dirlist})
ENDMACRO()
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
SUBDIRLIST(dirs ${CMAKE_CURRENT_SOURCE_DIR}/src)
foreach(dir ${dirs})
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/${dir})
endforeach()

#add cups and zmq
include_directories("/usr/include/cups/")
link_libraries("cups")

include_directories(${CMAKE_CURRENT_LIST_DIR}/src/DDLog/)
file(GLOB_RECURSE SRC_CPP ${CMAKE_CURRENT_LIST_DIR}/src/*.cpp ${CMAKE_CURRENT_LIST_DIR}/3rdparty/*.cpp)
file(GLOB_RECURSE SRC_H ${CMAKE_CURRENT_LIST_DIR}/src/*.h ${CMAKE_CURRENT_LIST_DIR}/3rdparty/*.h)

# 静态截图钩子（调试/验证用，DM_SHOT / DM_SHOT_DIR 环境变量门控，见 src/Tool/shot_hook.h）
# 显式列出而非依赖 GLOB：改 CMakeLists 会触发已有 build 目录自动 reconfigure，
# 避免新增文件时 GLOB 不刷新导致 undefined reference
# 发布打包可用 -DENABLE_SHOT_HOOK=OFF 完全去掉（此时为死代码零残留）
option(ENABLE_SHOT_HOOK "Enable env-gated static screenshot hook (debug/verification only)" ON)
if(ENABLE_SHOT_HOOK)
    add_definitions(-DENABLE_SHOT_HOOK)
    list(APPEND SRC_CPP ${CMAKE_CURRENT_LIST_DIR}/src/Tool/shot_hook.cpp)
    list(APPEND SRC_H ${CMAKE_CURRENT_LIST_DIR}/src/Tool/shot_hook.h)
endif()

# Define Qt components
set(QT_COMPONENTS
    Gui
    Widgets
    DBus
    LinguistTools
    Network
    Concurrent
    Sql
    Svg
    SvgWidgets
    Xml
    Core
)

# Add components only available in Qt6, remove SvgWidgets from Qt5
if(${QT_VERSION_MAJOR} EQUAL 6)
    list(APPEND QT_COMPONENTS OpenGL OpenGLWidgets)
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.10.0)
        list(APPEND QT_COMPONENTS CorePrivate)
    endif()
else()
    # Remove SvgWidgets for Qt5 (not available)
    list(REMOVE_ITEM QT_COMPONENTS SvgWidgets)
endif()

# Find Qt package with detected version
find_package(PkgConfig REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS ${QT_COMPONENTS} REQUIRED)

# Find Dtk package with mapped version
find_package(Dtk${DTK_VERSION_MAJOR} COMPONENTS
    Widget
    Core
    REQUIRED
)

# Define external dependency package names based on Qt version
if(${QT_VERSION_MAJOR} EQUAL 6)
    set(POLKITQT_NAME "PolkitQt6-1")
    set(QAPT_NAME "QApt-qt6")
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    set(POLKITQT_NAME "PolkitQt5-1")
    set(QAPT_NAME "QApt")
else()
    message(FATAL_ERROR "Unsupported QT_VERSION_MAJOR: ${QT_VERSION_MAJOR}")
endif()

# Find external dependencies
find_package(${POLKITQT_NAME} REQUIRED)
if(NOT DISABLE_DRIVER)
    find_package(${QAPT_NAME} REQUIRED)
    include_directories(${${QAPT_NAME}_INCLUDE_DIRS})
endif()
include_directories(${Qt${QT_VERSION_MAJOR}Gui_PRIVATE_INCLUDE_DIRS})

# Tell CMake to create the executable
add_executable(${PROJECT_NAME} ${SRC_CPP} ${SRC_H} ${APP_QRC})
target_include_directories(${APP_BIN_NAME} PUBLIC ${DtkWidget_INCLUDE_DIRS} ${OBJECT_BINARY_DIR})

# Link libraries with dynamic Qt/DTK versions
if(${QT_VERSION_MAJOR} EQUAL 6)
    target_link_libraries(${APP_BIN_NAME}
        Dtk${DTK_VERSION_MAJOR}::Core
        Dtk${DTK_VERSION_MAJOR}::Widget
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::CorePrivate
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::DBus
        Qt${QT_VERSION_MAJOR}::Xml
        Qt${QT_VERSION_MAJOR}::Network
        ${POLKITQT_NAME}::Agent
    )
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    target_link_libraries(${APP_BIN_NAME}
        ${DtkWidget_LIBRARIES}
        ${DtkCore_LIBRARIES}
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::DBus
        Qt${QT_VERSION_MAJOR}::Xml
        Qt${QT_VERSION_MAJOR}::Network
        ${POLKITQT_NAME}::Agent
    )
else()
    message(FATAL_ERROR "Unsupported QT_VERSION_MAJOR: ${QT_VERSION_MAJOR}")
endif()
if(NOT DISABLE_DRIVER)
    target_link_libraries(${APP_BIN_NAME} ${QAPT_NAME})
endif()

# Install files
install(TARGETS deepin-devicemanager DESTINATION ${CMAKE_INSTALL_BINDIR})
file(GLOB APP_QM_FILES "translations/*.qm")
install(FILES ${APP_QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/deepin-devicemanager/translations)
install(FILES ${APP_DESKTOP} DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${APP_ICON_FILE} DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(DIRECTORY ${APP_RES_DIR}/deepin-devicemanager DESTINATION ${CMAKE_INSTALL_DATADIR}/deepin-manual/manual-assets/application/)
install(FILES ${APP_AUTHENTICATION} DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES ${CMAKE_SOURCE_DIR}/deepin-devicemanager/assets/deepin-devicemanager.json DESTINATION /usr/share/deepin-log-viewer/deepin-log.conf.d/)
#hw机型增加DConfig配置
set(APPID org.deepin.devicemanager)
set(configFile ${PROJECT_SOURCE_DIR}/assets/org.deepin.devicemanager.json)
if(${QT_VERSION_MAJOR} EQUAL 6)
    if (DEFINED DSG_DATA_DIR)
        message("-- DConfig is supported by DTK")
        dtk_add_config_meta_files(APPID ${APPID} FILES ${configFile})
    endif()
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    if (DEFINED DSG_DATA_DIR)
        message("-- DConfig is supported by DTK")
        dconfig_meta_files(APPID ${APPID} FILES ${configFile})
    endif()
else()
    message(FATAL_ERROR "Unsupported QT_VERSION_MAJOR: ${QT_VERSION_MAJOR}")
endif()

# 注：单元测试已外移至顶层 test/deepin-devicemanager/，由根 CMakeLists 统一挂载
