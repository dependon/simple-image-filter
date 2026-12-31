/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 统一线性图标：内置轻量 SVG 子集解析 + QPainter 绘制，
 * 不依赖 QtSvg 模块（无 DTK / 精简 Qt 环境也能编译）。
 */
#include "icons.h"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStringList>

namespace ui {
namespace {

// 解析 SVG path 的 M/L/H/V/C/Q/Z 指令（含相对指令），生成 QPainterPath
QPainterPath parsePath(const QString &d)
{
    static const QRegularExpression tokenizer(QStringLiteral("[MmLlHhVvCcQqZz]|-?(?:\\d+\\.?\\d*|\\.\\d+)"));
    QPainterPath path;
    QPointF cur, start;
    QChar cmd;
    QVector<qreal> nums;
    int i = 0;

    auto consume = [&](QChar c) {
        const bool rel = c.isLower();
        const QChar up = c.toUpper();
        auto take = [&]() { return nums[i++]; };
        auto point = [&](bool relative) {
            const qreal px = take();
            const qreal py = take();
            const QPointF p(px, py);
            return relative ? p + cur : p;
        };

        if (up == QLatin1Char('Z')) {
            path.closeSubpath();
            cur = start;
            return;
        }
        if (up == QLatin1Char('M')) {
            bool first = true;
            while (i + 2 <= nums.size()) {
                const QPointF p = point(rel);
                if (first) {
                    path.moveTo(p);
                    start = cur = p;
                    first = false;
                } else {
                    path.lineTo(p);
                    cur = p;
                }
            }
        } else if (up == QLatin1Char('L')) {
            while (i + 2 <= nums.size()) {
                const QPointF p = point(rel);
                path.lineTo(p);
                cur = p;
            }
        } else if (up == QLatin1Char('H')) {
            while (i < nums.size()) {
                const qreal x = take();
                cur.setX(rel ? cur.x() + x : x);
                path.lineTo(cur);
            }
        } else if (up == QLatin1Char('V')) {
            while (i < nums.size()) {
                const qreal y = take();
                cur.setY(rel ? cur.y() + y : y);
                path.lineTo(cur);
            }
        } else if (up == QLatin1Char('C')) {
            while (i + 6 <= nums.size()) {
                const QPointF c1 = point(rel);
                const QPointF c2 = point(rel);
                const QPointF p = point(rel);
                path.cubicTo(c1, c2, p);
                cur = p;
            }
        } else if (up == QLatin1Char('Q')) {
            while (i + 4 <= nums.size()) {
                const QPointF c1 = point(rel);
                const QPointF p = point(rel);
                path.quadTo(c1, p);
                cur = p;
            }
        }
    };

    auto it = tokenizer.globalMatch(d);
    while (it.hasNext()) {
        const QString tok = it.next().captured();
        const QChar first = tok.at(0);
        if (first.isLetter()) {
            if (!cmd.isNull())
                consume(cmd);
            nums.clear();
            i = 0; // 重置数字游标，否则后续命令会读到越界默认值 0
            cmd = first;
            if (cmd == QLatin1Char('Z') || cmd == QLatin1Char('z')) {
                consume(cmd);
                cmd = QChar();
            }
        } else {
            nums.append(tok.toDouble());
        }
    }
    if (!cmd.isNull())
        consume(cmd);
    return path;
}

struct Shape {
    QPainterPath path;
    bool filled = false;
};

QVector<Shape> parseShapes(const QString &body, const QColor &color)
{
    QVector<Shape> shapes;
    static const QRegularExpression pathRe(
        QStringLiteral("<path\\s+d='([^']*)'([^>]*)>"));
    static const QRegularExpression rectRe(
        QStringLiteral("<rect\\s+x='([^']*)'\\s+y='([^']*)'\\s+width='([^']*)'\\s+height='([^']*)'([^>]*)>"));
    static const QRegularExpression circleRe(
        QStringLiteral("<circle\\s+cx='([^']*)'\\s+cy='([^']*)'\\s+r='([^']*)'([^>]*)>"));

    auto isFilled = [](const QString &attrs) {
        return attrs.contains(QStringLiteral("fill='")) && !attrs.contains(QStringLiteral("fill='none'"));
    };

    for (auto it = pathRe.globalMatch(body); it.hasNext();) {
        const auto m = it.next();
        Shape s;
        s.path = parsePath(m.captured(1));
        s.filled = isFilled(m.captured(2));
        shapes.append(s);
    }
    for (auto it = rectRe.globalMatch(body); it.hasNext();) {
        const auto m = it.next();
        QPainterPath p;
        const qreal rx = m.captured(5).contains(QStringLiteral("rx='")) ? 2.0 : 0.0;
        if (rx > 0)
            p.addRoundedRect(QRectF(m.captured(1).toDouble(), m.captured(2).toDouble(),
                                    m.captured(3).toDouble(), m.captured(4).toDouble()), rx, rx);
        else
            p.addRect(QRectF(m.captured(1).toDouble(), m.captured(2).toDouble(),
                             m.captured(3).toDouble(), m.captured(4).toDouble()));
        Shape s;
        s.path = p;
        s.filled = isFilled(m.captured(5));
        shapes.append(s);
    }
    for (auto it = circleRe.globalMatch(body); it.hasNext();) {
        const auto m = it.next();
        const qreal cx = m.captured(1).toDouble(), cy = m.captured(2).toDouble(), r = m.captured(3).toDouble();
        Shape s;
        s.path.addEllipse(QRectF(cx - r, cy - r, 2 * r, 2 * r));
        s.filled = isFilled(m.captured(4));
        shapes.append(s);
    }
    Q_UNUSED(color)
    return shapes;
}

} // namespace

QString svgData(const QString &name, const QColor &color)
{
    static const QHash<QString, QString> paths = {
        {QStringLiteral("open"),
         QStringLiteral("<rect x='3' y='5' width='18' height='15' rx='2'/><path d='M3 9h18M8 3h8'/>"
                        "<circle cx='12' cy='14' r='3'/>")},
        {QStringLiteral("adjust"),
         QStringLiteral("<path d='M4 7h16M4 12h16M4 17h16'/><circle cx='9' cy='7' r='2' fill='%1'/>"
                        "<circle cx='15' cy='12' r='2' fill='%1'/><circle cx='10' cy='17' r='2' fill='%1'/>")},
        {QStringLiteral("filter"),
         QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M12 3v18M3 12h18'/><path d='M5.6 5.6l12.8 12.8'/>")},
        {QStringLiteral("crop"),
         QStringLiteral("<path d='M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4'/><rect x='7' y='7' width='10' height='10'/>")},
        {QStringLiteral("local"),
         QStringLiteral("<path d='M4 20l1-4L15 6l3 3L8 19l-4 1z'/><path d='M13 8l3 3'/><path d='M4 20l4-1'/>")},
        {QStringLiteral("annotate"),
         QStringLiteral("<path d='M15.5 4.5l4 4L9 19l-5 1 1-5z'/><path d='M13 7l4 4'/><path d='M4 21h9'/>")},
        {QStringLiteral("tool_select"),
         QStringLiteral("<path d='M6 3.5l12.5 7.2-5.6 1.4L10 18z'/>")},
        {QStringLiteral("tool_brush"),
         QStringLiteral("<path d='M4 20c2.2-.7 4-1 5.4-2.3l8.4-8.4-3.1-3.1-8.4 8.4C5 15.9 4.7 17.8 4 20z'/><path d='M13.6 6.2l3.1 3.1'/>")},
        {QStringLiteral("tool_highlight"),
         QStringLiteral("<path d='M6 18.5L18 6.5'/><path d='M5 20h14'/>")},
        {QStringLiteral("tool_eraser"),
         QStringLiteral("<path d='M8 20l-4-4 9-9 5 5-8 8z'/><path d='M9 9l5 5'/><path d='M4 20h16'/>")},
        {QStringLiteral("tool_line"),
         QStringLiteral("<path d='M5 19L19 5'/>")},
        {QStringLiteral("tool_arrow"),
         QStringLiteral("<path d='M5 19L19 5'/><path d='M11 5h8v8'/>")},
        {QStringLiteral("tool_rect"),
         QStringLiteral("<rect x='4' y='6.5' width='16' height='11'/>")},
        {QStringLiteral("tool_roundrect"),
         QStringLiteral("<rect x='4' y='6.5' width='16' height='11' rx='4'/>")},
        {QStringLiteral("tool_ellipse"),
         QStringLiteral("<path d='M20.5 12C20.5 15.6 16.7 18.5 12 18.5C7.3 18.5 3.5 15.6 3.5 12C3.5 8.4 7.3 5.5 12 5.5C16.7 5.5 20.5 8.4 20.5 12Z'/>")},
        {QStringLiteral("tool_text"),
         QStringLiteral("<path d='M5 6.5V4.5h14v2'/><path d='M12 4.5v15'/><path d='M8.8 19.5h6.4'/>")},
        {QStringLiteral("export"),
         QStringLiteral("<path d='M12 4v12M8 12l4 4 4-4'/><path d='M4 17v3h16v-3'/>")},
        {QStringLiteral("undo"),   QStringLiteral("<path d='M9 7L4 12l5 5'/><path d='M4 12h9c3.9 0 7 3.1 7 7'/>")},
        {QStringLiteral("redo"),   QStringLiteral("<path d='M15 7l5 5-5 5'/><path d='M20 12h-9c-3.9 0-7 3.1-7 7'/>")},
        {QStringLiteral("compare"),QStringLiteral("<rect x='3' y='4' width='18' height='16' rx='2'/><path d='M12 4v16'/><path d='M8 10l-2 2 2 2M16 10l2 2-2 2'/>")},
        {QStringLiteral("help"),   QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M9.5 9C9.5 7.5 11 7 12 7C13.5 7 14.5 8 14.5 9C14.5 11 12 11 12 13'/><circle cx='12' cy='17' r='0.9' fill='%1'/>")},
        {QStringLiteral("minus"),  QStringLiteral("<path d='M5 12h14'/>")},
        {QStringLiteral("plus"),   QStringLiteral("<path d='M5 12h14M12 5v14'/>")},
        {QStringLiteral("fit"),    QStringLiteral("<path d='M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5'/>")},
        {QStringLiteral("grid"),   QStringLiteral("<rect x='3' y='3' width='18' height='18' rx='2'/><path d='M9 3v18M15 3v18M3 9h18M3 15h18'/>")},
        {QStringLiteral("close"),  QStringLiteral("<path d='M6 6l12 12M18 6L6 18'/>")},
        {QStringLiteral("min"),    QStringLiteral("<path d='M5 12h14'/>")},
        {QStringLiteral("max"),    QStringLiteral("<rect x='5' y='5' width='14' height='14'/>")},
        {QStringLiteral("check"),  QStringLiteral("<path d='M5 12l4 4 10-10'/>")},
        {QStringLiteral("rotate_l"),QStringLiteral("<path d='M7 7C7 3 17 3 17 7'/><path d='M7 3v4h4'/><path d='M12 9v6'/>")},
        {QStringLiteral("rotate_r"),QStringLiteral("<path d='M17 7C17 3 7 3 7 7'/><path d='M17 3v4h-4'/><path d='M12 9v6'/>")},
        {QStringLiteral("flip_h"), QStringLiteral("<path d='M12 3v18'/><path d='M8 7L4 12l4 5V7zM16 7l4 5-4 5V7z'/>")},
        {QStringLiteral("flip_v"), QStringLiteral("<path d='M3 12h18'/><path d='M7 8l5-4 5 4H7zM7 16l5 4 5-4H7z'/>")},
    };
    const QString col = color.name();
    QString body = paths.value(name, paths.value(QStringLiteral("help")));
    if (body.contains(QStringLiteral("%1")))
        body = body.arg(col);
    return QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' "
                          "viewBox='0 0 24 24' fill='none' stroke='%1' stroke-width='1.8' "
                          "stroke-linecap='round' stroke-linejoin='round'>%2</svg>")
        .arg(col, body);
}

QIcon icon(const QString &name, const QColor &color)
{
    // 按常用尺寸分别超采样绘制（2x 绘制后缩小），避免依赖 devicePixelRatio 的 QIcon 尺寸歧义，
    // 在 1x / 2x 屏幕上都能得到清晰、大小正确的线性图标。
    QIcon result;
    const int sizes[] = {16, 18, 20, 22, 24, 32, 48};
    const QString body = svgData(name, color);
    for (int sz : sizes) {
        const qreal scale = 2.0 * sz / 24.0;
        QPixmap hi(sz * 2, sz * 2);
        hi.fill(Qt::transparent);
        QPainter p(&hi);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(scale, scale);
        QPen pen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        for (const Shape &s : parseShapes(body, color)) {
            if (s.filled) {
                p.setPen(Qt::NoPen);
                p.setBrush(color);
                p.drawPath(s.path);
                p.setBrush(Qt::NoBrush);
                p.setPen(pen);
            } else {
                p.drawPath(s.path);
            }
        }
        p.end();
        result.addPixmap(hi.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    return result;
}

} // namespace ui
