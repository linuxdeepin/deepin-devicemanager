// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

const QString commonFontFamily_ = "Noto Sans CJK TC";
const int leftDeviceListViewMinWidth_ = 177;
const int NameLength_ = 120;
const int DeviceWidgetMargin_ = 10;
const int DeviceWidgetContentMarginLeft_ = 18;
const int DeviceWidgetContentMarginTop_ = 10;
const int DeviceWidgetContentMarginRight_ = 0;
const int DeviceWidgetContentMarginBottom_ = 20;
const int contextMenuWidth_ = 150;

#define GenerateTsItem 0
const QString DEVICEINFO_PATH = "/tmp/device-info";

constexpr const char* AUTH_ACTION = "com.deepin.deepin-devicemanager.checkAuthentication";

constexpr char kCheckAuthFailed[] { "CheckAuthFailed" };
constexpr char kServerIsRunning[] { "1" };
constexpr char kServerNotRunning[] { "0" };

constexpr char kSpecialBoardName[] { "LXKT-FTD3-N8" };
