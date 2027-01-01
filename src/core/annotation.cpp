/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "annotation.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

namespace Annotation {
namespace {

bool isLightColor(const QColor &c)
{
    return (0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF()) > 0.62;
}

QPainterPath strokePath(const QVector<QPointF> &pts)
{
    QPainterPath path;
    if (pts.isEmpty())
        return path;
    path.moveTo(pts.first());
    if (pts.size() == 2) {
        path.lineTo(pts.last());
        return path;
    }
    for (int i = 1; i + 1 < pts.size(); ++i) {
        const QPointF mid = (pts.at(i) + pts.at(i + 1)) / 2.0;
        path.quadTo(pts.at(i), mid);
    }
    path.lineTo(pts.last());
    return path;
}

double segmentLength(const QVector<QPointF> &pts)
{
    double len = 0.0;
    for (int i = 1; i < pts.size(); ++i)
        len += std::hypot(pts.at(i).x() - pts.at(i - 1).x(), pts.at(i).y() - pts.at(i - 1).y());
    return len;
}

double strokePad(const Object &obj)
{
    if (obj.tool == Tool::Arrow)
        return std::max(obj.width * 2.1, 12.0);
    if (obj.tool == Tool::Rect || obj.tool == Tool::RoundRect || obj.tool == Tool::Ellipse) {
        if (obj.fill == FillMode::Solid)
            return 4.0;
    }
    return obj.width / 2.0 + 4.0;
}

} // namespace

QString toolName(Tool tool)
{
    switch (tool) {
    case Tool::Select:    return QStringLiteral("选择");
    case Tool::Brush:     return QStringLiteral("画笔");
    case Tool::Highlight: return QStringLiteral("高亮笔");
    case Tool::Eraser:    return QStringLiteral("橡皮擦");
    case Tool::Line:      return QStringLiteral("直线");
    case Tool::Arrow:     return QStringLiteral("箭头");
    case Tool::Rect:      return QStringLiteral("矩形");
    case Tool::RoundRect: return QStringLiteral("圆角矩形");
    case Tool::Ellipse:   return QStringLiteral("椭圆");
    case Tool::Text:      return QStringLiteral("文字");
    }
    return QString();
}

QString toolHint(Tool tool)
{
    switch (tool) {
    case Tool::Select:    return QStringLiteral("点击对象选中 · 拖动移动 · 拖角点缩放 · Delete 删除 · 双击文字改字");
    case Tool::Brush:     return QStringLiteral("按住拖动自由绘制，松开完成");
    case Tool::Highlight: return QStringLiteral("按住拖动绘制半透明高亮（荧光笔效果），不遮挡下方内容");
    case Tool::Eraser:    return QStringLiteral("拖动擦除笔迹；碰到箭头/形状/文字会整体删除，可撤销");
    case Tool::Line:      return QStringLiteral("拖动绘制直线，按住 Shift 吸附 45°");
    case Tool::Arrow:     return QStringLiteral("从起点拖到终点绘制箭头，按住 Shift 吸附 45°");
    case Tool::Rect:      return QStringLiteral("拖动绘制矩形，按住 Shift 画正方形");
    case Tool::RoundRect: return QStringLiteral("拖动绘制圆角矩形，按住 Shift 画正方形");
    case Tool::Ellipse:   return QStringLiteral("拖动绘制椭圆，按住 Shift 画正圆");
    case Tool::Text:      return QStringLiteral("点击图片位置输入文字，Enter 确认，Shift+Enter 换行");
    }
    return QString();
}

QList<Tool> drawingTools()
{
    return {Tool::Select, Tool::Brush, Tool::Highlight, Tool::Eraser, Tool::Line,
            Tool::Arrow, Tool::Rect, Tool::RoundRect, Tool::Ellipse, Tool::Text};
}

bool isShape(Tool tool)
{
    return tool == Tool::Rect || tool == Tool::RoundRect || tool == Tool::Ellipse;
}

bool isStrokeTool(Tool tool)
{
    return tool == Tool::Brush || tool == Tool::Highlight;
}

bool isHighlightFriendlyColor(const QColor &color)
{
    static const QList<QRgb> friendly = {
        0xFFD43B, 0x35C47C, 0x22C7C7, 0xF05FCB, 0xFF9F43, 0xFFFFFF
    };
    return friendly.contains(color.rgb() & 0xFFFFFF);
}

double highlightOpacity()
{
    return 0.46;
}

QFont textFont(const Object &obj)
{
    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(std::max(8, qRound(obj.fontSize)));
    font.setBold(obj.bold);
    return font;
}

QSizeF measureText(const Object &obj)
{
    const QFontMetricsF fm(textFont(obj));
    const QStringList lines = obj.text.split(QLatin1Char('\n'));
    double w = 0.0;
    for (const QString &line : lines) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 11, 0)
        w = std::max(w, fm.horizontalAdvance(line));
#else
        w = std::max(w, fm.width(line));
#endif
    }
    const int n = std::max(1, static_cast<int>(lines.size()));
    const double h = fm.ascent() + (n - 1) * fm.lineSpacing() + fm.descent();
    return QSizeF(w, h);
}

QRectF textBBox(const Object &obj)
{
    if (obj.text.isEmpty())
        return QRectF(obj.textPos, QSizeF(1, 1));
    return QRectF(obj.textPos, measureText(obj));
}

QRectF plateRect(const Object &obj)
{
    const double pad = obj.fontSize * 0.28;
    return textBBox(obj).adjusted(-pad, -pad, pad, pad);
}

QRectF visualBBox(const Object &obj)
{
    if (obj.tool == Tool::Text) {
        if (obj.plate)
            return plateRect(obj);
        const double pad = std::max(4.0, obj.fontSize * 0.08);
        return textBBox(obj).adjusted(-pad, -pad, pad, pad);
    }

    QRectF box;
    if (isStrokeTool(obj.tool)) {
        if (obj.points.isEmpty())
            return QRectF();
        double minX = obj.points.first().x(), maxX = minX;
        double minY = obj.points.first().y(), maxY = minY;
        for (const QPointF &p : obj.points) {
            minX = std::min(minX, p.x());
            maxX = std::max(maxX, p.x());
            minY = std::min(minY, p.y());
            maxY = std::max(maxY, p.y());
        }
        box = QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
    } else if (obj.tool == Tool::Line || obj.tool == Tool::Arrow) {
        box = QRectF(obj.p1, obj.p2).normalized();
    } else {
        box = obj.rect.normalized();
    }
    const double pad = strokePad(obj);
    return box.adjusted(-pad, -pad, pad, pad);
}

void paintObject(QPainter &p, const Object &obj)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    if (isStrokeTool(obj.tool)) {
        if (obj.points.isEmpty()) {
            p.restore();
            return;
        }
        QPen pen(obj.color, std::max(0.5, obj.width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        if (obj.tool == Tool::Highlight)
            p.setOpacity(highlightOpacity());
        p.drawPath(strokePath(obj.points));
        p.restore();
        return;
    }

    if (obj.tool == Tool::Line || obj.tool == Tool::Arrow) {
        QPen pen(obj.color, std::max(0.5, obj.width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.drawLine(obj.p1, obj.p2);
        if (obj.tool == Tool::Arrow) {
            const double a = std::atan2(obj.p2.y() - obj.p1.y(), obj.p2.x() - obj.p1.x());
            const double hl = std::max(obj.width * 3.5, 12.0);
            const double spread = 0.44;
            const QPointF w1 = obj.p2 - QPointF(hl * std::cos(a - spread), hl * std::sin(a - spread));
            const QPointF w2 = obj.p2 - QPointF(hl * std::cos(a + spread), hl * std::sin(a + spread));
            QPolygonF head;
            head << obj.p2 << w1 << w2;
            p.setPen(QPen(obj.color, std::max(1.0, obj.width * 0.25), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(obj.color);
            p.drawPolygon(head);
        }
        p.restore();
        return;
    }

    if (isShape(obj.tool)) {
        const QRectF r = obj.rect.normalized();
        const bool filled = obj.fill == FillMode::Solid || obj.fill == FillMode::Both;
        const bool stroked = obj.fill != FillMode::Solid;
        p.setBrush(filled ? QBrush(obj.color) : QBrush(Qt::NoBrush));
        if (stroked)
            p.setPen(QPen(obj.color, std::max(0.5, obj.width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        else
            p.setPen(Qt::NoPen);
        if (obj.tool == Tool::Rect) {
            p.drawRect(r);
        } else if (obj.tool == Tool::RoundRect) {
            const double radius = std::min(r.width(), r.height()) * 0.18;
            p.drawRoundedRect(r, radius, radius);
        } else {
            p.drawEllipse(r);
        }
        p.restore();
        return;
    }

    if (obj.tool == Tool::Text) {
        const QFont font = textFont(obj);
        const QFontMetricsF fm(font);
        if (obj.plate) {
            const double radius = std::max(6.0, obj.fontSize * 0.26);
            p.setPen(Qt::NoPen);
            p.setBrush(isLightColor(obj.color) ? QColor(14, 17, 23, 189) : QColor(255, 255, 255, 230));
            p.drawRoundedRect(plateRect(obj), radius, radius);
        }
        p.setFont(font);
        p.setPen(obj.color);
        const QStringList lines = obj.text.split(QLatin1Char('\n'));
        double baseline = obj.textPos.y() + fm.ascent();
        const double step = fm.lineSpacing();
        for (const QString &line : lines) {
            p.drawText(QPointF(obj.textPos.x(), baseline), line);
            baseline += step;
        }
        p.restore();
        return;
    }

    p.restore();
}

void paintScene(QPainter &p, const Scene &scene)
{
    for (const Object &obj : scene)
        paintObject(p, obj);
}

QImage renderScene(const QImage &base, const Scene &scene)
{
    if (base.isNull())
        return base;
    if (scene.isEmpty())
        return base;
    QImage out = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        paintScene(p, scene);
    }
    return out.convertToFormat(QImage::Format_ARGB32);
}

int hitTest(const Scene &scene, const QPointF &pt, double tolerance)
{
    for (int i = scene.size() - 1; i >= 0; --i) {
        const Object &obj = scene.at(i);
        const QRectF box = visualBBox(obj);
        if (!box.isValid())
            continue;
        if (box.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pt))
            return obj.id;
    }
    return -1;
}

bool validObject(const Object &obj)
{
    switch (obj.tool) {
    case Tool::Brush:
    case Tool::Highlight:
        return obj.points.size() >= 2 && segmentLength(obj.points) > 6.0;
    case Tool::Line:
    case Tool::Arrow:
        return std::hypot(obj.p2.x() - obj.p1.x(), obj.p2.y() - obj.p1.y()) > 10.0;
    case Tool::Rect:
    case Tool::RoundRect:
    case Tool::Ellipse: {
        const QRectF r = obj.rect.normalized();
        return r.width() > 8.0 && r.height() > 8.0;
    }
    case Tool::Text:
        return !obj.text.trimmed().isEmpty();
    default:
        return false;
    }
}

void translateObject(Object &obj, const QPointF &delta)
{
    if (isStrokeTool(obj.tool)) {
        for (QPointF &p : obj.points)
            p += delta;
    } else if (obj.tool == Tool::Line || obj.tool == Tool::Arrow) {
        obj.p1 += delta;
        obj.p2 += delta;
    } else if (obj.tool == Tool::Text) {
        obj.textPos += delta;
    } else {
        obj.rect.translate(delta);
    }
}

void scaleObject(Object &obj, const QRectF &fromBox, const QRectF &toBox)
{
    const double ow = std::max(1.0, fromBox.width());
    const double oh = std::max(1.0, fromBox.height());
    const double sx = toBox.width() / ow;
    const double sy = toBox.height() / oh;
    auto fx = [&](double x) { return toBox.left() + (x - fromBox.left()) * sx; };
    auto fy = [&](double y) { return toBox.top() + (y - fromBox.top()) * sy; };
    auto mapPoint = [&](const QPointF &p) { return QPointF(fx(p.x()), fy(p.y())); };

    if (isStrokeTool(obj.tool)) {
        for (QPointF &p : obj.points)
            p = mapPoint(p);
    } else if (obj.tool == Tool::Line || obj.tool == Tool::Arrow) {
        obj.p1 = mapPoint(obj.p1);
        obj.p2 = mapPoint(obj.p2);
    } else if (obj.tool == Tool::Text) {
        const double s = (sx + sy) / 2.0;
        obj.fontSize = std::max(10.0, obj.fontSize * s);
        obj.textPos = mapPoint(obj.textPos);
    } else {
        const QPointF a = mapPoint(obj.rect.normalized().topLeft());
        const QPointF b = mapPoint(obj.rect.normalized().bottomRight());
        obj.rect = QRectF(a, b).normalized();
    }
}

bool eraseAt(Scene &scene, const QPointF &pt, double radius, int *nextId, int *selectedId)
{
    bool changed = false;
    Scene next;
    next.reserve(scene.size());

    for (const Object &obj : scene) {
        if (isStrokeTool(obj.tool)) {
            const QVector<QPointF> &pts = obj.points;
            if (pts.isEmpty())
                continue;
            auto hit = [&](const QPointF &p) {
                return std::hypot(p.x() - pt.x(), p.y() - pt.y()) <= radius + obj.width / 2.0;
            };
            bool any = false;
            for (const QPointF &p : pts) {
                if (hit(p)) {
                    any = true;
                    break;
                }
            }
            if (!any) {
                next.append(obj);
                continue;
            }
            changed = true;
            if (selectedId && *selectedId == obj.id)
                *selectedId = -1;

            QVector<QVector<QPointF>> segments;
            QVector<QPointF> cur;
            for (const QPointF &p : pts) {
                if (hit(p)) {
                    if (cur.size() >= 2)
                        segments.append(cur);
                    cur.clear();
                } else {
                    cur.append(p);
                }
            }
            if (cur.size() >= 2)
                segments.append(cur);

            bool first = true;
            for (const QVector<QPointF> &seg : segments) {
                if (segmentLength(seg) < 6.0)
                    continue;
                Object piece = obj;
                piece.points = seg;
                if (!first && nextId)
                    piece.id = ++(*nextId);
                first = false;
                next.append(piece);
            }
        } else {
            const QRectF box = visualBBox(obj);
            if (box.isValid()) {
                const double dx = std::max(std::max(box.left() - pt.x(), 0.0), pt.x() - box.right());
                const double dy = std::max(std::max(box.top() - pt.y(), 0.0), pt.y() - box.bottom());
                if (std::hypot(dx, dy) <= radius) {
                    changed = true;
                    if (selectedId && *selectedId == obj.id)
                        *selectedId = -1;
                    continue;
                }
            }
            next.append(obj);
        }
    }
    if (changed)
        scene = next;
    return changed;
}

} // namespace Annotation
