// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <DApplication>
#include <DPaletteHelper>
#include <DPalette>

#include <QPainter>
#include <QStyleOptionViewItem>

#include "headerinfotableDelegate.h"

DWIDGET_USE_NAMESPACE

HeaderInfoDelegate::HeaderInfoDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void HeaderInfoDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    QWidget *wnd = DApplication::activeWindow();
    DPalette::ColorGroup cg = wnd ? DPalette::Active : DPalette::Inactive;
    auto palette = DPaletteHelper::instance()->palette(option.widget);

    // 交替背景色在绘制时实时获取（BUG-384733）：偶数行 Base、奇数行 ItemBackground，
    // 与原 updateData 中 colorEven/colorOdd 的交替逻辑一致，主题切换后立即生效
    // 注意：Base 是 QPalette::ColorRole，ItemBackground 是 DPalette::ColorType，
    // 两者类型不同不能用三元表达式合并
    QColor background;
    if (index.row() % 2 == 0) {
        background = palette.color(cg, DPalette::Base);
    } else {
        background = palette.color(cg, DPalette::ItemBackground);
    }
    painter->fillRect(opt.rect, background);

    if (opt.state & QStyle::State_Selected) {
        QColor highlightColor = palette.color(cg, DPalette::HighlightedText);
        opt.palette.setColor(QPalette::Text, highlightColor);
        opt.palette.setColor(QPalette::WindowText, highlightColor);
    } else {
        QColor normalColor = palette.color(cg, DPalette::Text);
        opt.palette.setColor(QPalette::Text, normalColor);
        opt.palette.setColor(QPalette::WindowText, normalColor);
    }

    QStyledItemDelegate::paint(painter, opt, index);
}
