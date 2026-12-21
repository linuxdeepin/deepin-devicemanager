# Copyright (C) 2019-2026 Uniontech Software Technology Co.,Ltd.
# SPDX-FileCopyrightText: 2019-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.7)

# tests 已外移至顶层 test/，源码树仍在各子项目内，统一用变量指回
set(SERVER_PRJ_DIR "${CMAKE_CURRENT_LIST_DIR}/../../deepin-devicemanager-server")

if (NOT DEFINED VERSION)
    set(VERSION 5.5.10.1)
endif ()

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option (PERF_ON "Use provided math implementation" ON)

# 设置包含头文件的时候不用包含路径 begin ****************************************************************************************
macro(SUBDIRLIST result curdir)
    file(GLOB children RELATIVE ${curdir} ${curdir}/*)
    set(dirlist "")
    foreach(child ${children})
        if(IS_DIRECTORY ${curdir}/${child})
            LIST(APPEND dirlist ${child})
        endif()
    endforeach()
    set(${result} ${dirlist})
endmacro()
include_directories(${SERVER_PRJ_DIR}/deepin-deviceinfo/src)
include_directories(${SERVER_PRJ_DIR}/deepin-devicecontrol/src)
# DDLog header (shared from client source)
include_directories(${CMAKE_CURRENT_LIST_DIR}/../../deepin-devicemanager/src/DDLog)
# qdbus-qt6 service header
include_directories(/usr/include/deepin-qdbus-service)
SUBDIRLIST(deviceinfo_dirs ${SERVER_PRJ_DIR}/deepin-deviceinfo/src)
SUBDIRLIST(devicecontrol_dirs ${SERVER_PRJ_DIR}/deepin-devicecontrol/src)
foreach(subdir ${deviceinfo_dirs})
    include_directories(${SERVER_PRJ_DIR}/deepin-deviceinfo/src/${subdir})
endforeach()
foreach(subdir ${devicecontrol_dirs})
    include_directories(${SERVER_PRJ_DIR}/deepin-devicecontrol/src/${subdir})
endforeach()
# 设置包含头文件的时候不用包含路径 end ****************************************************************************************

find_package(GTest REQUIRED)
include_directories(${GTEST_INCLUDE_DIRS})

# 定义一个宏来根据QT_VERSION选择性执行代码
macro(SET_QT_VERSION)
  if(${QT_VERSION_MAJOR} EQUAL 6)
    # Qt6 环境
    find_package(PkgConfig REQUIRED)
    find_package(Qt6 COMPONENTS 
        Core
        Gui 
        Widgets 
        DBus 
        Sql 
        Network
        REQUIRED)

    find_package(Dtk6 COMPONENTS
        Widget
        Core
        REQUIRED
    )
    find_package(PolkitQt6-1 REQUIRED)
  elseif(${QT_VERSION_MAJOR} EQUAL 5)
    # Qt5 环境
    find_package(PkgConfig REQUIRED)
    find_package(Qt5Widgets REQUIRED)
    find_package(Qt5 COMPONENTS DBus REQUIRED)
    find_package(Qt5Gui REQUIRED)
    find_package(Qt5Sql REQUIRED)
    find_package(DtkWidget REQUIRED)
    find_package(Qt5Network REQUIRED)
    find_package(DtkCore REQUIRED)
    find_package(PolkitQt5-1 REQUIRED)
  else()
    message(FATAL_ERROR "Unsupported QT_VERSION: ${QT_VERSION}")
  endif()
endmacro()

# 调用宏
SET_QT_VERSION()

if(NOT DISABLE_DRIVER)
    if(${QT_VERSION_MAJOR} EQUAL 6)
        find_package(QApt-qt6 REQUIRED)
        include_directories(${QApt-qt6_INCLUDE_DIRS})
        set(QAPT_LIB QApt-qt6)
    elseif(${QT_VERSION_MAJOR} EQUAL 5)
        find_package(QApt REQUIRED)
        include_directories(${QApt_INCLUDE_DIRS})
        set(QAPT_LIB QApt)
    else()
        message(FATAL_ERROR "Unsupported QT_VERSION: ${QT_VERSION_MAJOR}")
    endif()

    PKG_SEARCH_MODULE(kmod REQUIRED libkmod IMPORTED_TARGET)
endif()

# 测试目标名固定：tests 已外移至顶层 test/，由根 CMakeLists 直接挂载，
# 不再从子项目作用域继承 PROJECT_NAME（避免与客户端测试目标重名）
set(PROJECT_NAME_TEST
    deepin-devicemanager-server-test)

ADD_COMPILE_OPTIONS(-fno-access-control)

#src
file(GLOB_RECURSE INFO_SRCS
     ${SERVER_PRJ_DIR}/deepin-deviceinfo/src/*.cpp
    )
file(GLOB_RECURSE CONTROL_SRCS
     ${SERVER_PRJ_DIR}/deepin-devicecontrol/src/*.cpp
    )
# remove src main.cpp or will multi define
list(REMOVE_ITEM INFO_SRCS ${SERVER_PRJ_DIR}/deepin-deviceinfo/src/plugin.cpp)
list(REMOVE_ITEM CONTROL_SRCS ${SERVER_PRJ_DIR}/deepin-devicecontrol/src/main.cpp)
# deepin-devicecontrol 与 deepin-deviceinfo 各有一个同名 ControlInterface（均含 Q_OBJECT），
# 同一二进制编译会导致 moc 重定义与符号冲突；devicecontrol 侧仅被已排除的 main.cpp 使用，
# 故测试目标仅保留 deviceinfo 侧
list(REMOVE_ITEM CONTROL_SRCS ${SERVER_PRJ_DIR}/deepin-devicecontrol/src/controlinterface.cpp)
if(DISABLE_DRIVER)
    list(FILTER CONTROL_SRCS EXCLUDE REGEX "/drivercontrol/")
endif()

#test src
file(GLOB_RECURSE TEST_SRC_CPP ${CMAKE_CURRENT_LIST_DIR}/src/*.cpp)
file(GLOB_RECURSE TEST_SRC_H ${CMAKE_CURRENT_LIST_DIR}/src/*.h)

link_libraries("udev")

add_executable(${PROJECT_NAME_TEST} ${INFO_SRCS} ${CONTROL_SRCS} ${TEST_SRC_CPP} ${TEST_SRC_H})

include_directories("/usr/include/cups/")

target_include_directories(${PROJECT_NAME_TEST} PUBLIC 
    ${DtkWidget_INCLUDE_DIRS}
    ${OBJECT_BINARY_DIR}
    )

if(${QT_VERSION_MAJOR} EQUAL 6)
    # Qt6 environment
    target_link_libraries(${PROJECT_NAME_TEST}
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    Qt6::Sql
    Qt6::Network
    Dtk6::Core
    Dtk6::Widget
    ${GTEST_LIBRARIES}
    ${GTEST_MAIN_LIBRARIES}
    PolkitQt6-1::Agent
    pthread
    cups
    )
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    # Qt5 environment
    target_link_libraries(${PROJECT_NAME_TEST}
    Qt5::Core
    Qt5::Gui
    Qt5::Widgets
    Qt5::DBus
    Qt5::Sql
    Qt5::Network
    ${DtkWidget_LIBRARIES}
    ${DtkCore_LIBRARIES}
    ${DtkGUI_LIBRARIES}
    ${GTEST_LIBRARIES}
    ${GTEST_MAIN_LIBRARIES}
    PolkitQt5-1::Agent
    pthread
    cups
    )
else()
    message(FATAL_ERROR "Unsupported QT_VERSION: ${QT_VERSION_MAJOR}")
endif()
if(NOT DISABLE_DRIVER)
    target_link_libraries(${PROJECT_NAME_TEST}
        kmod
        ${QAPT_LIB}
    )
endif()

# 设置添加gocv相关信息的输出
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g -fprofile-arcs -ftest-coverage -fstack-protector-strong -D_FORTIFY_SOURCE=2 -z noexecstack -pie -fPIC -z lazy")

if(CMAKE_SAFETYTEST STREQUAL "CMAKE_SAFETYTEST_ARG_ON")
  #安全测试选项
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g -fsanitize=undefined,address -O2")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g -fsanitize=undefined,address -O2")
endif()

# t24 补充：QSignalSpy 需要 QtTest 库（仅当 Qt6::Test 目标存在时链接，不影响 Qt5 构建）
find_package(Qt6 QUIET COMPONENTS Test)
if(TARGET Qt6::Test)
    target_link_libraries(${PROJECT_NAME_TEST}
    Qt6::Test
    )
endif()

# ===================== [ut-t30] Server 热插拔与杂项测试补充（仅追加，不改动既有行） =====================
# 1) stub-ext 标准打桩库（3rdparty/stub，支持 set_lamda）
include_directories(${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub)
target_sources(${PROJECT_NAME_TEST} PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub/stub-shadow.cpp
)
# 注：QSignalSpy 所需的 QtTest 模块已由上方 t24 补充段统一链接，此处不再重复。

# 2) plugin.cpp 在上方被移出测试目标（避免 main 符号冲突），此处重新纳入以覆盖 DSMRegister/DSMUnRegister
target_sources(${PROJECT_NAME_TEST} PRIVATE
    ${SERVER_PRJ_DIR}/deepin-deviceinfo/src/plugin.cpp
)

# 3) customgpuinfo/main.cpp 自带 main() 且仅依赖 Qt Core，使用独立测试二进制
add_executable(customgpuinfo-test
    ${CMAKE_CURRENT_LIST_DIR}/customgpuinfo/test_customgpuinfo_main.cpp
)
target_include_directories(customgpuinfo-test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub
)
target_sources(customgpuinfo-test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub/stub-shadow.cpp
)
if(${QT_VERSION_MAJOR} EQUAL 6)
    target_link_libraries(customgpuinfo-test
        Qt6::Core
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        pthread
    )
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    target_link_libraries(customgpuinfo-test
        Qt5::Core
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        pthread
    )
endif()
set_property(TARGET customgpuinfo-test PROPERTY CXX_STANDARD 17)

# deepin-npuinfo 自带 main() 且仅依赖 Qt Core，使用独立测试二进制
add_executable(deepin-npuinfo-test
    ${CMAKE_CURRENT_LIST_DIR}/npumodelinfo/test_deepin_npuinfo_main.cpp
)
target_include_directories(deepin-npuinfo-test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub
)
target_sources(deepin-npuinfo-test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/3rdparty/stub/stub-shadow.cpp
)
if(${QT_VERSION_MAJOR} EQUAL 6)
    target_link_libraries(deepin-npuinfo-test
        Qt6::Core
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        pthread
    )
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    target_link_libraries(deepin-npuinfo-test
        Qt5::Core
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        pthread
    )
endif()
set_property(TARGET deepin-npuinfo-test PROPERTY CXX_STANDARD 17)

# ---------------- APPEND (ut-t25): ControlInterface(devicecontrol) 专用测试二进制 ----------------
# deepin-devicecontrol 与 deepin-deviceinfo 各有一个同名 ControlInterface(均含 Q_OBJECT)，
# 不能与主测试二进制(已编 deviceinfo 侧)同链；本目标只编 devicecontrol 侧源码 + control-ut/ 用例。
file(GLOB_RECURSE CTRL_UT_SRCS ${SERVER_PRJ_DIR}/deepin-devicecontrol/src/*.cpp)
list(REMOVE_ITEM CTRL_UT_SRCS ${SERVER_PRJ_DIR}/deepin-devicecontrol/src/main.cpp)
file(GLOB CTRL_UT_TESTS ${CMAKE_CURRENT_LIST_DIR}/control-ut/*.cpp)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
# ControlInterface(devicecontrol) 构造依赖该宏(initPolicy 配置路径)，与 deepin-devicecontrol/CMakeLists.txt 一致
add_definitions(-DSERVICE_CONFIG_DIR="${CMAKE_INSTALL_PREFIX}/share/deepin-service-manager/")
add_executable(control-test ${CTRL_UT_SRCS} ${CTRL_UT_TESTS}
    ${CMAKE_CURRENT_LIST_DIR}/src/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/stub.h
)
target_include_directories(control-test PRIVATE
    ${SERVER_PRJ_DIR}/deepin-devicecontrol/src
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/control-ut
)
if(${QT_VERSION_MAJOR} EQUAL 6)
    target_link_libraries(control-test
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::DBus
        Qt6::Sql
        Qt6::Network
        Qt6::Test
        Dtk6::Core
        Dtk6::Widget
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        PolkitQt6-1::Agent
        deepin-qdbus-service
        pthread
        cups
    )
elseif(${QT_VERSION_MAJOR} EQUAL 5)
    target_link_libraries(control-test
        Qt5::Core
        Qt5::Gui
        Qt5::Widgets
        Qt5::DBus
        Qt5::Sql
        Qt5::Network
        Qt5::Test
        ${DtkWidget_LIBRARIES}
        ${DtkCore_LIBRARIES}
        ${DtkGUI_LIBRARIES}
        ${GTEST_LIBRARIES}
        ${GTEST_MAIN_LIBRARIES}
        PolkitQt5-1::Agent
        deepin-qdbus-service
        pthread
        cups
    )
else()
    message(FATAL_ERROR "Unsupported QT_VERSION: ${QT_VERSION_MAJOR}")
endif()
if(NOT DISABLE_DRIVER)
    target_link_libraries(control-test
        kmod
        ${QAPT_LIB}
    )
endif()
# 主测试二进制补链 Qt6::Test：DriverControl 新增用例使用 QSignalSpy
if(NOT TARGET ${PROJECT_NAME_TEST})
    message(FATAL_ERROR "main test target missing")
endif()
target_link_libraries(${PROJECT_NAME_TEST} Qt${QT_VERSION_MAJOR}::Test)
