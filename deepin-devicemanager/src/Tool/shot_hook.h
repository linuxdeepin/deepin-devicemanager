// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 静态截图钩子（仅供调试/验证，不参与业务逻辑）
//
// 环境变量（未设置 DM_SHOT / DM_SHOT_DIR 时本文件为空操作，零开销）：
//   DM_SHOT=/path/out.png        单张截图：主窗口渲染完成后抓图保存并退出
//   DM_SHOT_DIR=/path/dir        批量截图：逐个左侧设备分类各抓一张，文件名带序号+分类名
//   DM_SHOT_MENU=hardware|driver 标题栏菜单：hardware(默认) / driver(驱动管理)
//   DM_SHOT_CAT=<序号|显示名>     左侧分类：序号从 0 起（自动跳过分隔行），或传显示文本
//   DM_SHOT_SIZE=1000x802        覆盖窗口尺寸（默认用程序自身尺寸）
//                                **整页入图靠这个**：窗口加高（如 1000x2000），本项目右侧正文是
//                                随窗口拉伸而不是滚动，加高比滚动更可靠
//   DM_SHOT_SETTLE_MS=900        切页后等待渲染的毫秒数（默认 900）
//   DM_SHOT_READY_TIMEOUT_MS=30000  等待设备信息加载完成的超时（默认 30s）
//   DM_SHOT_ROW=<序号|last>      选中多设备页表格的某一行（如内存第 2 条、CPU 第 6 个核）
//   DM_SHOT_ROWS=all             本页表格逐行各抓一张（文件名追加 -rNN）
//   DM_SHOT_EXPAND=1             把所有"更多"按钮点开（长页面整页入图）
//   DM_SHOT_SCROLL=<像素|bottom>  滚动右侧滚动区（只对真有滚动范围的生效，如正文 TextBrowser）
//   DM_SHOT_HOVER=x,y            抓图前向该坐标处的控件注入悬停（列表项/按钮/表格行高亮）
//   DM_SHOT_TOOLTIP=x,y          同上并投递 ToolTip 事件，抓图时把气泡提示窗口贴回图里
//   DM_SHOT_CONTEXT=x,y          在坐标处模拟右键，抓应用的右键菜单（QMenu::exec，抓完自动关闭）
//   DM_SHOT_GRAB=screen          整屏抓（含窗口装饰/阴影），需 xcb/dxcb（xvfb + WM）
//   DM_SHOT_MARGIN=<px>          整屏抓时向外扩的像素（把合成器阴影框进来，默认 0）
//   DM_SHOT_KEEP=1               抓完不退出，便于人工查看窗口
//
// 关于"DTK 样式"（重要）：
//   默认 offscreen 下 dde-qt6integration 的平台主题插件没加载 → 调色板退化（浅色、无图标、
//   无表格斑马纹），看着比真机素很多。**启动前**设 QT_QPA_PLATFORMTHEME=deepin 即可拿回完整样式：
//     QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=deepin DM_SHOT=/tmp/x.png ./<exe>
//   必须在进程启动前设（平台插件在 QApplication 构造时就选定了），程序内改无效。
//   还要标题栏窗口按钮/圆角/阴影：dxcb 是 xcb 派生插件，离屏起不来（会崩），得
//     xvfb-run -a env QT_QPA_PLATFORM=dxcb DM_SHOT=/tmp/x.png ./<exe>
//   圆角/阴影/模糊属合成器（dde-wm/kwin）效果，离屏和 Xvfb 都拿不到，只能真实会话抓屏。

#ifndef SHOT_HOOK_H
#define SHOT_HOOK_H

class QWidget;

namespace ShotHook {

/**
 * @brief armed: 是否启用了截图钩子（DM_SHOT 或 DM_SHOT_DIR 非空）
 */
bool armed();

void installDebugTranslator();

void applyDebugTheme();

/**
 * @brief arm: 在主窗口构造完成后调用一次；未启用钩子时为空操作
 * @param mainWindow 应用主窗口（DMainWindow）
 */
void arm(QWidget *mainWindow);

} // namespace ShotHook

#endif // SHOT_HOOK_H
