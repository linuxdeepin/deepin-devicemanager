#!/bin/bash

# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

# 兼容流水线 tests/ 目录约定：Jenkins Gerrit-unittest-check 按固定路径
# <仓库>/tests/test-prj-running.sh 查找项目自带测试脚本，而本仓库的统一
# 测试入口位于顶层 test/ 目录。此转发脚本保持两套路径均可独立运行。
exec bash "$(dirname "$0")/../test/test-prj-running.sh" "$@"
