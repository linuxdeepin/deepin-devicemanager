// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shot_hook.h"

#include <DButtonBox>
#include <DGuiApplicationHelper>
#include <DCommandLinkButton>
#include <QMainWindow>
#include <DStackedWidget>

#include <QAbstractItemModel>
#include <QAbstractScrollArea>
#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMenu>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QCursor>
#include <QMenu>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QTranslator>
#include <QWidget>
#include <QtDebug>

#include "DeviceListView.h"
#include "DeviceWidget.h"
#include "PageDetail.h"        // DetailButton：右侧"更多"展开按钮
#include "PageListView.h"
#include "PageTableHeader.h"   // 多设备页的表格（选中行）
#include "TableWidget.h"
#include "logtreeview.h"

DWIDGET_USE_NAMESPACE

namespace ShotHook {
namespace {

struct Step {
    QString menu;   // hardware / driver
    QString cat;    // 左侧分类：序号（跳过 Separator）或显示名
    QString out;    // 输出文件
};

int envInt(const char *key, int defVal)
{
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(key, &ok);
    return ok ? v : defVal;
}

QString slugify(const QString &text)
{
    QString out;
    for (const QChar &ch : text) {
        out.append(ch.isLetterOrNumber() ? ch : QChar('_'));
    }
    return out.isEmpty() ? QStringLiteral("item") : out;
}

class Runner : public QObject
{
public:
    explicit Runner(QWidget *win)
        : QObject(win)
        , m_win(win)
    {
        m_buttonBox = win->findChild<DButtonBox *>(QStringLiteral("MpButtonBox"));
        m_stack = win->findChild<DStackedWidget *>(QString(), Qt::FindDirectChildrenOnly);
        // 注意：DeviceWidget 被 addWidget 到 DStackedWidget 后父对象变成 stack，
        // 不能再按 MainWindow 的直接子对象找（Qt::FindDirectChildrenOnly 会返回 nullptr）
        m_deviceWidget = win->findChild<DeviceWidget *>();
        if (m_deviceWidget) {
            m_pageList = m_deviceWidget->findChild<PageListView *>();
        }
        if (m_pageList) {
            m_catList = m_pageList->findChild<DeviceListView *>();
        }

        m_settleMs = envInt("DM_SHOT_SETTLE_MS", 900);
        m_readyTimeoutMs = envInt("DM_SHOT_READY_TIMEOUT_MS", 30000);
        m_keep = qgetenv("DM_SHOT_KEEP") == QByteArray("1");
        m_expand = qgetenv("DM_SHOT_EXPAND") == QByteArray("1");
        m_scroll = qEnvironmentVariable("DM_SHOT_SCROLL");
        m_row = qEnvironmentVariable("DM_SHOT_ROW");
        m_rowsAll = qEnvironmentVariable("DM_SHOT_ROWS") == QLatin1String("all");
        m_hover = qEnvironmentVariable("DM_SHOT_HOVER");
        m_tooltip = qEnvironmentVariable("DM_SHOT_TOOLTIP");
        m_context = qEnvironmentVariable("DM_SHOT_CONTEXT");
        m_contextDir = qEnvironmentVariable("DM_SHOT_DIR");
        m_grabScreen = qEnvironmentVariable("DM_SHOT_GRAB") == QLatin1String("screen");
        m_margin = qBound(0, envInt("DM_SHOT_MARGIN", 0), 512);   // 整屏抓余量封顶
        m_elapsed.start();
    }

    void start()
    {
        applySize();
        qWarning() << "[shot] armed, single:" << qEnvironmentVariable("DM_SHOT")
                   << "dir:" << qEnvironmentVariable("DM_SHOT_DIR")
                   << "settle(ms):" << m_settleMs;
        waitReady();
    }

private:
    // ── 环境变量 → 抓图步骤 ────────────────────────────────────────────
    void buildSteps()
    {
        m_steps.clear();

        const QString single = qEnvironmentVariable("DM_SHOT");
        const QString menu = qEnvironmentVariable("DM_SHOT_MENU").isEmpty()
                             ? QStringLiteral("hardware")
                             : qEnvironmentVariable("DM_SHOT_MENU");

        if (!single.isEmpty()) {
            m_steps << Step{menu, qEnvironmentVariable("DM_SHOT_CAT"), single};
            return;
        }

        const QString dir = qEnvironmentVariable("DM_SHOT_DIR");
        if (dir.isEmpty() || m_catList == nullptr || m_catList->model() == nullptr) {
            return;
        }
        QDir().mkpath(dir);
        QAbstractItemModel *model = m_catList->model();
        int seq = 0;
        for (int row = 0; row < model->rowCount(); ++row) {
            const QString text = model->index(row, 0).data(Qt::DisplayRole).toString();
            if (text.isEmpty() || text == QLatin1String("Separator")) {
                continue;   // 分隔行不可选
            }
            const QString name = QStringLiteral("%1-%2").arg(seq, 2, 10, QChar('0')).arg(slugify(text));
            const QString out = QDir(dir).filePath(name + QStringLiteral(".png"));
            m_steps << Step{QStringLiteral("hardware"), QString::number(seq), out};
            ++seq;
        }
    }

    void applySize()
    {
        const QString size = qEnvironmentVariable("DM_SHOT_SIZE");
        if (size.isEmpty()) {
            return;
        }
        if (size == QLatin1String("auto")) {
            m_autoHeight = true;
            m_baseHeight = m_win->height();
            return;
        }
        const int kMaxDim = 8192;
        const QStringList wh = size.split(QLatin1Char('x'), Qt::SkipEmptyParts);
        bool okW = false, okH = false;
        const int w = wh.size() >= 1 ? wh.at(0).toInt(&okW) : 0;
        const int h = wh.size() == 2 ? wh.at(1).toInt(&okH) : 0;
        if (wh.size() == 1 && okW) {
            m_win->resize(m_win->width(), qBound(1, w, kMaxDim));
        } else if (wh.size() == 2 && okW && okH) {
            m_win->resize(qBound(1, w, kMaxDim), qBound(1, h, kMaxDim));
        } else {
            qWarning() << "[shot] bad DM_SHOT_SIZE:" << size;
        }
    }

    int contentHeight()
    {
        int h = 0;
        const QList<QAbstractScrollArea *> areas = m_win->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *area : areas) {
            if (!area->isVisible()) {
                continue;
            }
            QWidget *viewport = area->viewport();
            int inner = 0;
            const QList<QWidget *> kids = viewport->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
            for (QWidget *k : kids) {
                inner = qMax(inner, k->sizeHint().height() + k->y());
            }
            if (inner <= 0) {
                continue;
            }
            area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            area->setMinimumHeight(inner);
            area->setMaximumHeight(inner);
            m_fittedAreas << area;
            h = qMax(h, inner);
        }
        return h;
    }

    void resetAutoHeight()
    {
        if (!m_autoHeight) {
            return;
        }
        for (QAbstractScrollArea *sa : m_fittedAreas) {
            sa->setMinimumHeight(0);
            sa->setMaximumHeight(QWIDGETSIZE_MAX);
            sa->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        }
        m_fittedAreas.clear();
        m_win->setMaximumHeight(QWIDGETSIZE_MAX);
        m_win->resize(m_win->width(), m_baseHeight);
    }

    void preGrowWindowForExpand()
    {
        const QList<QAbstractItemView *> views = m_win->findChildren<QAbstractItemView *>();
        int rows = 0;
        for (QAbstractItemView *v : views) {
            if (v->isVisible() && v->model()) {
                rows = qMax(rows, v->model()->rowCount());
            }
        }
        if (rows <= 0) {
            return;
        }
        const int ROW_HEIGHT = 36;   // DetailTreeView::ROW_HEIGHT
        auto *mw = qobject_cast<QMainWindow *>(m_win);
        QWidget *central = mw ? mw->centralWidget() : nullptr;
        const int chrome = central ? (m_win->height() - central->height()) : 120;
        const int want = rows * ROW_HEIGHT + chrome + 400;   // 400：表格上方的头部/摘要区
        if (want > m_win->height()) {
            m_win->setMaximumHeight(qMax(want, m_win->maximumHeight()));
            m_win->resize(m_win->width(), qMin(want, 8000));
            qWarning() << "[shot] pre-grow for expand: rows" << rows << "-> height" << m_win->height();
        }
    }

    void fitHeightToContent()
    {
        auto *mw = qobject_cast<QMainWindow *>(m_win);
        QWidget *central = mw ? mw->centralWidget() : nullptr;
        if (central == nullptr) {
            return;
        }
        const int inner = contentHeight();
        if (inner <= 0) {
            return;
        }
        const int chrome = m_win->height() - central->height();
        const int h = qBound(m_win->height(), inner + chrome + 8, 8000);
        if (h != m_win->height()) {
            m_win->setMaximumHeight(h);
            m_win->resize(m_win->width(), h);
            qWarning() << "[shot] auto height" << m_win->width() << "x" << h;
        }
    }

    // ── 等设备信息加载完成（分类列表填充 + 已切到设备页）─────────────────
    bool isReady() const
    {
        if (m_catList == nullptr || m_catList->model() == nullptr) {
            return false;
        }
        if (m_catList->model()->rowCount() <= 1) {
            return false;   // 空列表/只有分隔行 = 数据还没填
        }
        if (m_stack && m_deviceWidget && m_stack->currentWidget() != m_deviceWidget) {
            return false;   // 还停在"正在检测"等待页
        }
        return true;
    }

    void waitReady()
    {
        if (!isReady() && m_elapsed.elapsed() <= m_readyTimeoutMs) {
            QTimer::singleShot(200, this, &Runner::waitReady);
            return;
        }
        if (isReady()) {
            qWarning() << "[shot] ready after" << m_elapsed.elapsed() << "ms";
        } else {
            qWarning() << "[shot] ready timeout after" << m_elapsed.elapsed() << "ms, shooting anyway";
        }
        buildSteps();
        if (m_steps.isEmpty()) {
            qWarning() << "[shot] nothing to shoot, abort";
            finish();
            return;
        }
        QTimer::singleShot(300, this, &Runner::nextStep);
    }

    // ── 抓图主流程 ───────────────────────────────────────────────────
    // 一个 step = 一次菜单/分类切换；开启 DM_SHOT_ROWS=all 时再按表格行展开成多张
    void nextStep()
    {
        if (m_index >= m_steps.size()) {
            finish();
            return;
        }
        resetAutoHeight();
        const Step &s = m_steps.at(m_index);
        applyMenu(s.menu);
        applyCategory(s.cat);
        m_rowsResolved = false;
        m_rows.clear();
        m_rowIdx = 0;
        scheduleShot();
    }

    void scheduleShot()
    {
        // 顺序有讲究：先选表格行（详情会跟着换），再展开"更多"（撑高），
        // 再注入悬停/气泡，最后滚动并抓图
        QTimer::singleShot(m_settleMs / 4, this, &Runner::applyRowForCurrentShot);
        QTimer::singleShot(m_settleMs / 2, this, &Runner::applyExpand);
        QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::applyHoverAndTooltip);
        QTimer::singleShot(m_settleMs / 2, this, &Runner::applyContextMenu);
        if (!m_context.isEmpty()) {
            // 右键菜单是 QMenu::exec() 的嵌套循环：到点先把它关掉让 exec 返回，
            // applyContextMenu 再把菜单 popup() 出来（非阻塞），抓图时它才是可见的
            QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::closeMenus);
        }
        QTimer::singleShot(m_settleMs, this, &Runner::grabAndAdvance);
    }

    // 本 step 要抓的行清单：DM_SHOT_ROWS=all 取全部行，否则取 DM_SHOT_ROW 指定的单行
    void resolveRows()
    {
        if (m_rowsResolved) {
            return;
        }
        m_rowsResolved = true;

        LogTreeView *view = nullptr;
        TableWidget *table = nullptr;
        int rows = 0;
        if (!findTable(&view, &table, &rows)) {
            if (m_rowsAll || !m_row.isEmpty()) {
                qWarning() << "[shot] no visible device table on this page, row hook ignored";
            }
            return;
        }
        if (m_rowsAll) {
            for (int r = 0; r < rows; ++r) {
                m_rows << r;
            }
            qWarning() << "[shot] rows=all," << rows << "row(s) on this page";
            return;
        }
        if (m_row.isEmpty()) {
            return;
        }
        bool ok = false;
        const int row = m_row.startsWith(QLatin1String("last")) ? rows - 1 : m_row.toInt(&ok);
        if (!ok && !m_row.startsWith(QLatin1String("last"))) {
            qWarning() << "[shot] bad DM_SHOT_ROW:" << m_row;
            return;
        }
        if (row < 0 || row >= rows) {
            qWarning() << "[shot] row out of range:" << row << "rows:" << rows;
            return;
        }
        m_rows << row;
    }

    bool findTable(LogTreeView **view, TableWidget **table, int *rows)
    {
        if (m_deviceWidget == nullptr) {
            return false;
        }
        // 多设备页才有表格；同页可能存在多个 PageTableHeader（含隐藏页），只取可见的
        const QList<PageTableHeader *> headers = m_deviceWidget->findChildren<PageTableHeader *>();
        for (PageTableHeader *header : headers) {
            if (!header->isVisible()) {
                continue;
            }
            *view = header->findChild<LogTreeView *>();
            *table = header->findChild<TableWidget *>();
            if (*view == nullptr || (*view)->model() == nullptr || *table == nullptr) {
                continue;
            }
            *rows = (*view)->model()->rowCount();
            return true;
        }
        return false;
    }

    void applyRowForCurrentShot()
    {
        resolveRows();
        if (m_rowIdx >= m_rows.size()) {
            return;   // 没开行钩子 / 本页没有表格
        }
        const int row = m_rows.at(m_rowIdx);
        LogTreeView *view = nullptr;
        TableWidget *table = nullptr;
        int rows = 0;
        if (!findTable(&view, &table, &rows) || row >= rows) {
            return;
        }
        const QModelIndex idx = view->model()->index(row, 0);
        view->setCurrentIndex(idx);   // 视觉高亮，与鼠标点击一致
        // 走真实链路：TableWidget::slotItemClicked 是私有槽，正是鼠标 clicked 的入口
        // → emit itemClicked(row) → PageTableHeader → PageMultiInfo::slotItemClicked
        QMetaObject::invokeMethod(table, "slotItemClicked", Qt::DirectConnection,
                                  Q_ARG(QModelIndex, idx));
        qWarning() << "[shot] row" << row << "of" << rows;
    }

    QString currentShotPath() const
    {
        const Step &s = m_steps.at(m_index);
        if (m_rows.size() <= 1) {
            return s.out;
        }
        QString base = s.out;
        if (base.endsWith(QLatin1String(".png"))) {
            base.chop(4);
        }
        return QStringLiteral("%1-r%2.png").arg(base).arg(m_rows.at(m_rowIdx), 2, 10, QChar('0'));
    }

    void grabAndAdvance()
    {
        if (m_contextAuto) {
            return;   // auto 右键扫描期间由 shootAllContextMenus 接管
        }
        if (m_autoHeight) {
            QTimer::singleShot(m_settleMs, this, [this]() {
                fitHeightToContent();
                QTimer::singleShot(m_settleMs / 2, this, &Runner::grabNow);
            });
            return;
        }
        grabNow();
    }

    QPixmap trimBottomBlank(const QPixmap &src) const
    {
        QImage img = src.toImage();
        const int w = img.width();
        const int h = img.height();
        int minH = qMin(m_baseHeight, h);
        int y = h - 1;
        while (y >= minH) {
            const QRgb row = img.pixel(w / 2, y);
            bool blank = true;
            for (int x = 4; x < w - 4; x += 7) {
                if (qAbs(qGray(img.pixel(x, y)) - qGray(row)) > 12) {
                    blank = false;
                    break;
                }
            }
            if (!blank) {
                break;
            }
            --y;
        }
        if (y + 1 >= h) {
            return src;
        }
        return QPixmap::fromImage(img.copy(0, 0, w, qMax(minH, y + 9)));
    }

    void grabNow()
    {
        applyScroll();   // 布局在展开后可能重算过滚动范围，抓图前再滚一次（幂等）
        const QString path = currentShotPath();
        QPixmap pix = m_grabScreen ? grabScreen() : QPixmap();
        if (pix.isNull()) {
            pix = m_win->grab();   // 控件抓图：offscreen 可用，但没有窗口装饰/阴影
        }
        if (pix.isNull()) {
            qWarning() << "[shot] grab failed:" << path;
        } else {
            if (m_autoHeight) {
                pix = trimBottomBlank(pix);   // 撑高后底部可能多留白，裁掉
            }
            paintOverlays(pix);   // 气泡/右键菜单是独立顶层窗口，屏幕里抓不到就贴回来
            if (!pix.save(path)) {
                qWarning() << "[shot] save failed:" << path;
            } else {
                ++m_shots;
                qWarning() << "[shot] saved" << path << pix.width() << "x" << pix.height();
            }
        }
        closePopups();   // 右键菜单是 exec() 的嵌套循环，不关掉进程退不出去
        if (m_rowIdx + 1 < m_rows.size()) {
            ++m_rowIdx;       // 同一页的下一行
            scheduleShot();
            return;
        }
        ++m_index;
        nextStep();
    }

    void finish()
    {
        qWarning() << "[shot] done," << m_shots << "shot(s)";
        if (!m_keep) {
            QCoreApplication::quit();
        }
    }

    // ── 菜单/分类切换（走真实点击链路，保证界面真切过去）────────────────
    void applyMenu(const QString &menu)
    {
        if (m_buttonBox == nullptr || menu.isEmpty()) {
            return;
        }
        if (!m_buttonBox->isVisible()) {
            return;   // Qt6 构建 DISABLE_DRIVER / 特殊机型整块隐藏，属正常情况
        }
        const int id = menu.startsWith(QLatin1String("driver")) ? 1 : 0;
        const QList<QAbstractButton *> buttons = m_buttonBox->buttonList();
        if (id >= buttons.size()) {
            qWarning() << "[shot] menu out of range:" << menu;
            return;
        }
        if (!buttons.at(id)->isEnabled()) {
            qWarning() << "[shot] menu button disabled:" << menu;
            return;
        }
        buttons.at(id)->click();
    }

    // DM_SHOT_EXPAND=1：把所有"更多"展开（长页面整页入图）
    void applyExpand()
    {
        if (!m_expand || m_deviceWidget == nullptr) {
            return;
        }
        if (m_autoHeight) {
            preGrowWindowForExpand();
        }
        const QList<DCommandLinkButton *> buttons = m_deviceWidget->findChildren<DCommandLinkButton *>();
        int n = 0;
        int already = 0;
        for (DCommandLinkButton *b : buttons) {
            if (!b->isVisible()) {
                continue;
            }
            const QString text = b->text();
            const bool expanded = text.contains(QChar(0x6536)) || text.contains(QLatin1String("Collapse"), Qt::CaseInsensitive);
            if (expanded) {
                ++already;
                continue;
            }
            b->click();
            ++n;
        }
        qWarning() << "[shot] expanded" << n << "(\"More\"->clicked)," << already << "already expanded, total" << buttons.size();
    }

    // DM_SHOT_SCROLL=<像素|bottom>：把右侧滚动区滚到指定位置
    void applyScroll()
    {
        if (m_scroll.isEmpty() || m_deviceWidget == nullptr) {
            return;
        }
        // 注意：DTK 的 DScrollArea 直接继承 QAbstractScrollArea（不是 QScrollArea），
        // 所以必须按 QAbstractScrollArea 找，否则右侧滚动区根本抓不到
        const QList<QAbstractScrollArea *> areas = m_deviceWidget->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *area : areas) {
            if (!area->isVisible()) {
                continue;   // 隐藏页（overview/single/multi 同时存在，只有一个可见）
            }
            QScrollBar *bar = area->verticalScrollBar();
            if (bar == nullptr || bar->maximum() <= 0) {
                continue;
            }
            bar->setValue(m_scroll.startsWith(QLatin1String("bottom"))
                          ? bar->maximum() : qMin(m_scroll.toInt(), bar->maximum()));
            qWarning() << "[shot] scroll" << m_scroll << area->metaObject()->className()
                       << "->" << bar->value() << "/" << bar->maximum();
        }
    }

    // DM_SHOT_HOVER=x,y / DM_SHOT_TOOLTIP=x,y：向坐标处的控件注入悬停（+ 气泡）
    // 悬停态（列表项/按钮/表格行高亮）是控件自己画的，抓得到；
    // 气泡提示是独立顶层窗口（Qt::ToolTip），grab() 抓不到，抓完由 paintTooltips() 贴回。
    void applyHoverAndTooltip()
    {
        if (m_hover.isEmpty() && m_tooltip.isEmpty()) {
            return;
        }
        const QString spec = m_tooltip.isEmpty() ? m_hover : m_tooltip;
        const QStringList xy = spec.split(QLatin1Char(','));
        if (xy.size() != 2) {
            qWarning() << "[shot] bad hover/tooltip coord:" << spec;
            return;
        }
        const QPoint winPos(xy.at(0).toInt(), xy.at(1).toInt());
        QWidget *target = m_win->childAt(winPos);
        if (target == nullptr) {
            target = m_win;
        }
        const QPoint local = target->mapFrom(m_win, winPos);
        const QPointF localF(local);

        QHoverEvent hover(QEvent::HoverMove, localF, localF, QPointF(-1, -1));
        QCoreApplication::sendEvent(target, &hover);
        QMouseEvent move(QEvent::MouseMove, localF, target->mapToGlobal(local), Qt::NoButton,
                         Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &move);

        if (!m_tooltip.isEmpty()) {
            // 直接投递 ToolTip 帮助事件：控件（如 DListView/QAbstractItemView）会
            // 立刻 QToolTip::showText，不必等鼠标停留计时器
            QHelpEvent help(QEvent::ToolTip, local, target->mapToGlobal(local));
            QCoreApplication::sendEvent(target, &help);
        }
        qWarning() << "[shot] hover" << winPos << "->" << target->metaObject()->className()
                   << "local" << local << (m_tooltip.isEmpty() ? "" : "(+tooltip)");
    }

    // 整屏抓（含窗口装饰/合成器阴影）：需要真实 X server（xvfb + WM）
    QPixmap grabScreen() const
    {
        QScreen *screen = m_win->screen();
        if (screen == nullptr) {
            return QPixmap();
        }
        const QRect frame = m_win->frameGeometry();
        const QPixmap pix = screen->grabWindow(0, frame.x() - m_margin, frame.y() - m_margin,
                                              frame.width() + 2 * m_margin,
                                              frame.height() + 2 * m_margin);
        if (pix.isNull()) {
            qWarning() << "[shot] screen grab failed (需要 xcb/dxcb 平台，offscreen 没有屏幕)";
        }
        return pix;
    }

    // 把可见的气泡提示/右键菜单（Qt::ToolTip / Qt::Popup 顶层窗口）按窗口坐标贴回抓到的图
    void paintOverlays(QPixmap &pix)
    {
        const QPoint origin = m_win->mapToGlobal(QPoint(0, 0));
        const qreal scale = m_win->width() > 0 ? qreal(pix.width()) / qreal(m_win->width()) : 1.0;
        QPainter painter;
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            const Qt::WindowFlags flags = w->windowFlags();
            if (w == m_win || !w->isVisible()
                    || !(flags.testFlag(Qt::ToolTip) || flags.testFlag(Qt::Popup))) {
                continue;
            }
            const QPixmap tip = w->grab();
            if (tip.isNull()) {
                continue;
            }
            if (!painter.isActive()) {
                painter.begin(&pix);
            }
            const QPoint pos = w->mapToGlobal(QPoint(0, 0)) - origin;
            const QRectF target(QPointF(pos.x() * scale, pos.y() * scale),
                                QSizeF(tip.width(), tip.height()));
            if (flags.testFlag(Qt::Popup)) {
                // QMenu 是半透明背景的弹层，单抓它只有文字没有底板：先铺一层主题色底板再贴，
                // 否则在白底页面上菜单会"看不见"
                painter.fillRect(target, w->palette().color(QPalette::Window));
                painter.setPen(w->palette().color(QPalette::Mid));
                painter.drawRect(target.adjusted(0, 0, -1, -1));
            }
            painter.drawPixmap(target.topLeft(), tip);
            ++n;
        }
        if (painter.isActive()) {
            painter.end();
        }
        if (n > 0) {
            qWarning() << "[shot] composited" << n << "popup/tooltip window(s)";
        }
    }

    // DM_SHOT_CONTEXT=x,y：在坐标处的控件上模拟右键，触发应用自己的右键菜单
    // 注意：应用用的是 QMenu::exec()（嵌套事件循环），本函数会一直阻塞到菜单关闭；
    // 抓图定时器在嵌套循环里照样触发，抓完图由 closePopups() 关掉菜单再退出。
    void shootAllContextMenus()
    {
        QAbstractItemModel *model = m_catList ? m_catList->model() : nullptr;
        if (model == nullptr) {
            qWarning() << "[shot] no category model, auto context aborted";
            return;
        }
        m_contextAuto = true;
        int seq = 0;
        for (int row = 0; row < model->rowCount(); ++row) {
            const QString text = model->index(row, 0).data(Qt::DisplayRole).toString();
            if (text.isEmpty() || text == QLatin1String("Separator")) {
                continue;
            }
            applyCategory(QString::number(seq));
            const QString catText = text;
            const int seqCopy = seq;
            QTimer::singleShot(m_settleMs, this, [this, seqCopy, catText]() {
                triggerMenusForPage(seqCopy, catText);
            });
            ++seq;
            QEventLoop loop;
            m_pageLoop = &loop;
            QTimer::singleShot(m_settleMs * 3 + 4000, &loop, &QEventLoop::quit);
            loop.exec();
            m_pageLoop = nullptr;
        }
        closeMenus();
        m_contextAuto = false;
        qWarning() << "[shot] all context menus done";
        ++m_index;
        nextStep();   // auto 扫描接管了本 step 的抓图，由这里推进
    }

    void quitPageLoop()
    {
        if (m_pageLoop != nullptr) {
            m_pageLoop->quit();
        }
    }

    void triggerMenusForPage(int seq, const QString &catText)
    {
        QList<QObject *> targets;
        if (m_pageList) {
            targets << m_pageList;
        }
        const QList<QWidget *> pages = m_deviceWidget->findChildren<QWidget *>();
        for (QWidget *w : pages) {
            if (w->metaObject()->indexOfSlot("slotShowMenu(QPoint)") >= 0) {
                targets << w;
            }
        }
        int i = 0;
        for (QObject *obj : targets) {
            QTimer::singleShot(i * 1800, this, [this, obj, seq, i, catText]() {
                invokeShowMenuAndGrab(obj, seq, i, catText);
            });
            ++i;
        }
        QTimer::singleShot(i * 1800 + m_settleMs, this, &Runner::quitPageLoop);
    }

    void invokeShowMenuAndGrab(QObject *obj, int seq, int idx, const QString &catText)
    {
        QTimer::singleShot(m_settleMs / 2, this, &Runner::closeMenus);
        QMetaObject::invokeMethod(obj, "slotShowMenu", Qt::DirectConnection, Q_ARG(QPoint, QPoint(10, 10)));
        QTimer::singleShot(m_settleMs, this, [this, seq, idx, catText]() {
            const QList<QMenu *> menus = m_deviceWidget->findChildren<QMenu *>();
            int k = 0;
            for (QMenu *menu : menus) {
                if (menu->isVisible() || menu->actions().isEmpty()) {
                    continue;
                }
                const QString action = slugify(menu->actions().first()->text());
                const QString cat = slugify(catText);
                const QString name = QStringLiteral("%1-m%2-%3.png").arg(cat).arg(idx).arg(action);
                const QString path = QDir(m_contextDir).filePath(name);
                menu->popup(QCursor::pos());
                QTimer::singleShot(m_settleMs / 2, this, [this, path]() {
                    saveRawShot(path);
                    closeMenus();
                });
                ++k;
            }
            if (k == 0) {
                qWarning() << "[shot] no menu built for page" << seq << "target" << idx;
            }
        });
    }

    void saveRawShot(const QString &path)
    {
        QPixmap pix = m_grabScreen ? grabScreen() : m_win->grab();
        if (pix.isNull()) {
            qWarning() << "[shot] save failed:" << path;
            return;
        }
        paintOverlays(pix);   // 菜单是独立 Popup 窗口，合成进图里
        if (pix.save(path)) {
            ++m_shots;
            qWarning() << "[shot] saved" << path << pix.width() << "x" << pix.height();
        } else {
            qWarning() << "[shot] save failed:" << path;
        }
    }

    void applyContextMenu()
    {
        if (m_context.isEmpty()) {
            return;
        }
        if (m_context == QLatin1String("auto")) {
            shootAllContextMenus();
            return;
        }
        const QStringList xy = m_context.split(QLatin1Char(','));
        if (xy.size() != 2) {
            qWarning() << "[shot] bad DM_SHOT_CONTEXT:" << m_context;
            return;
        }
        const QPoint winPos(xy.at(0).toInt(), xy.at(1).toInt());
        // 往上找带 CustomContextMenu 策略的控件（视图的 viewport 本身没有策略）
        QWidget *target = m_win->childAt(winPos);
        while (target != nullptr && target != m_win
                && target->contextMenuPolicy() != Qt::CustomContextMenu
                && target->contextMenuPolicy() != Qt::ActionsContextMenu) {
            target = target->parentWidget();
        }
        if (target == nullptr || target == m_win) {
            qWarning() << "[shot] no context-menu widget at" << winPos;
            return;
        }
        const QPoint point = target->mapFrom(m_win, winPos);
        qWarning() << "[shot] context menu at" << winPos << "->" << target->metaObject()->className()
                   << "(阻塞到抓完图)";
        // 直接调应用的私有槽 slotShowMenu(point)：与 customContextMenuRequested 同一条链路，
        // 但绕开了"事件要落到视图 viewport 才触发自定义策略"的不确定性
        bool invoked = false;
        for (QObject *obj = target; obj != nullptr && obj != m_win; obj = obj->parent()) {
            const QMetaObject *mo = obj->metaObject();
            if (mo->indexOfSlot("slotShowMenu(QPoint)") >= 0) {
                invoked = QMetaObject::invokeMethod(obj, "slotShowMenu", Qt::DirectConnection,
                                                    Q_ARG(QPoint, point));
                qWarning() << "[shot] slotShowMenu on" << mo->className() << "point" << point
                           << "invoked=" << invoked;
                break;
            }
        }
        if (!invoked) {
            QContextMenuEvent ev(QContextMenuEvent::Mouse, point, target->mapToGlobal(point));
            QCoreApplication::sendEvent(target, &ev);
        }
        qWarning() << "[shot] context menu closed (exec returned)";

        // 无人值守环境（没有真实鼠标 grab/焦点）下 exec() 往往立即返回，菜单已关闭；
        // 但菜单对象和动作这时已经建好了，再 popup() 一次把它显示出来以便截图。
        // 注意：这是应用自己的 QMenu（objectName=MpMenu，动作由应用自己的槽添加）。
        const QList<QMenu *> menus = m_deviceWidget->findChildren<QMenu *>();
        for (QMenu *menu : menus) {
            if (menu->isVisible() || menu->actions().isEmpty()) {
                continue;
            }
            menu->popup(QCursor::pos());
            qWarning() << "[shot] menu re-popped for screenshot:"
                       << menu->objectName() << menu->actions().size() << "action(s)";
            return;
        }
    }

    void closeMenus()
    {
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_win || !w->isVisible() || !w->windowFlags().testFlag(Qt::Popup)) {
                continue;
            }
            w->close();
            ++n;
        }
        if (n > 0) {
            qWarning() << "[shot] closed" << n << "menu window(s) so exec() can return";
        }
    }

    void closePopups()
    {
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_win || !w->isVisible()) {
                continue;
            }
            if (w->windowFlags().testFlag(Qt::Popup) || w->windowFlags().testFlag(Qt::ToolTip)) {
                w->close();
                ++n;
            }
        }
        if (n > 0) {
            qWarning() << "[shot] closed" << n << "popup window(s)";
        }
    }

    void applyCategory(const QString &cat)
    {
        if (cat.isEmpty() || m_catList == nullptr || m_catList->model() == nullptr) {
            return;
        }
        QAbstractItemModel *model = m_catList->model();
        int row = -1;
        bool isNumber = false;
        const int wanted = cat.toInt(&isNumber);
        int seq = 0;
        for (int r = 0; r < model->rowCount(); ++r) {
            const QString text = model->index(r, 0).data(Qt::DisplayRole).toString();
            if (text == QLatin1String("Separator")) {
                continue;   // 分隔行不可选，序号也不计入
            }
            if (isNumber ? (seq == wanted) : (text == cat)) {
                row = r;
                break;
            }
            ++seq;
        }
        if (row < 0) {
            qWarning() << "[shot] category not found:" << cat;
            return;
        }
        const QModelIndex idx = model->index(row, 0);
        m_catList->setCurrentIndex(idx);
        // slotListViewItemClicked 是私有槽，经元对象调用可触发与鼠标点击完全相同的链路
        // （emit itemClicked → DeviceWidget → MainWindow::slotListItemClicked 刷新右侧）
        QMetaObject::invokeMethod(m_pageList, "slotListViewItemClicked", Qt::DirectConnection,
                                  Q_ARG(QModelIndex, idx));
    }

private:
    QWidget *m_win = nullptr;
    DButtonBox *m_buttonBox = nullptr;
    DStackedWidget *m_stack = nullptr;
    DeviceWidget *m_deviceWidget = nullptr;
    PageListView *m_pageList = nullptr;
    DeviceListView *m_catList = nullptr;
    QList<Step> m_steps;
    QList<int> m_rows;
    int m_index = 0;
    int m_rowIdx = 0;
    int m_shots = 0;
    int m_settleMs = 900;
    int m_readyTimeoutMs = 30000;
    bool m_keep = false;
    bool m_expand = false;
    bool m_rowsAll = false;
    bool m_rowsResolved = false;
    QString m_scroll;
    QString m_row;
    QString m_hover;
    QString m_tooltip;
    QString m_context;
    bool m_grabScreen = false;
    bool m_autoHeight = false;
    bool m_contextAuto = false;
    QEventLoop *m_pageLoop = nullptr;
    QString m_contextDir;
    int m_baseHeight = 0;
    QList<QAbstractScrollArea *> m_fittedAreas;
    int m_margin = 0;
    QElapsedTimer m_elapsed;
};

} // namespace

namespace {
QTranslator *g_debugTranslator = nullptr;

QString findQm(const QString &lang)
{
    const QString app = QCoreApplication::applicationName();
    const QString dir = QCoreApplication::applicationDirPath();

    QStringList dirs;
    const QString envDir = qEnvironmentVariable("DM_SHOT_QM_DIR");
    if (!envDir.isEmpty()) {
        dirs << envDir;
    }
    dirs << dir                                             // 有的项目 .qm 直接放 bin 目录
         << dir + QStringLiteral("/translations")
         << dir + QStringLiteral("/../translations")
         << dir + QStringLiteral("/../../deepin-devicemanager/translations")   // 源码树
         << QStringLiteral("/usr/share/") + app + QStringLiteral("/translations")
         << QStringLiteral("/usr/share/") + app;

    const QStringList names = {app + QStringLiteral("_") + lang + QStringLiteral(".qm"),
                               lang + QStringLiteral(".qm")};
    for (const QString &d : dirs) {
        for (const QString &n : names) {
            const QString path = d + QStringLiteral("/") + n;
            if (QFileInfo::exists(path)) {
                return path;
            }
        }
    }
    return QString();
}
} // namespace

bool armed()
{
    return !qEnvironmentVariableIsEmpty("DM_SHOT") || !qEnvironmentVariableIsEmpty("DM_SHOT_DIR");
}

void installDebugTranslator()
{
    const QString qm = qEnvironmentVariable("DM_SHOT_QM");
    const QString lang = qEnvironmentVariable("DM_SHOT_LANG");
    if (qm.isEmpty() && lang.isEmpty()) {
        return;
    }
    const QString path = qm.isEmpty() ? findQm(lang) : qm;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        qWarning() << "[shot] debug translator not found, qm:" << qm << "lang:" << lang;
        return;
    }
    g_debugTranslator = new QTranslator(QCoreApplication::instance());
    if (!g_debugTranslator->load(path)) {
        qWarning() << "[shot] debug translator load failed:" << path;
        delete g_debugTranslator;
        g_debugTranslator = nullptr;
        return;
    }
    QCoreApplication::installTranslator(g_debugTranslator);
    qWarning() << "[shot] debug translator installed:" << path;
}

void applyDebugTheme()
{
    const QString theme = qEnvironmentVariable("DM_SHOT_THEME").toLower();
    if (theme.isEmpty()) {
        return;
    }
    const auto type = (theme == QLatin1String("dark")) ? DGuiApplicationHelper::DarkType
                                                       : DGuiApplicationHelper::LightType;
    DGuiApplicationHelper::instance()->setPaletteType(type);
    qWarning() << "[shot] theme forced:" << theme;
}

void arm(QWidget *mainWindow)
{
    if (mainWindow == nullptr || !armed()) {
        return;
    }
    auto *runner = new Runner(mainWindow);
    runner->start();
}

} // namespace ShotHook
