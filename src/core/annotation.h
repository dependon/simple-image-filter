/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 标注与涂鸦：对象模型、渲染、命中测试、变换与橡皮擦。
 * 纯数据 + QPainter，不依赖任何 UI 控件，便于单元测试与导出合成。
 */
#ifndef CORE_ANNOTATION_H
#define CORE_ANNOTATION_H

#include <QColor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;

namespace Annotation {

enum class Tool {
    Select = 0,
    Brush,
    Highlight,
    Eraser,
    Line,
    Arrow,
    Rect,
    RoundRect,
    Ellipse,
    Text
};

enum class FillMode { None = 0, Solid, Both };

struct Object {
    int id = 0;
    Tool tool = Tool::Brush;
    QColor color = QColor(0xF2, 0x55, 0x5A);
    double width = 4.0;          // 描边宽度（图像像素）
    FillMode fill = FillMode::None;
    QVector<QPointF> points;     // 画笔 / 高亮笔迹（图像坐标）
    QPointF p1;                  // 直线 / 箭头起点
    QPointF p2;                  // 直线 / 箭头终点
    QRectF rect;                 // 矩形 / 圆角矩形 / 椭圆外接框（图像坐标）
    QString text;                // 文字内容（支持换行）
    QPointF textPos;             // 文字首行左上（图像坐标）
    double fontSize = 28.0;      // 字号（图像像素）
    bool bold = true;
    bool plate = true;           // 文字底片
};

using Scene = QVector<Object>;

QString toolName(Tool tool);
QString toolHint(Tool tool);
QList<Tool> drawingTools();
bool isShape(Tool tool);
bool isStrokeTool(Tool tool);
bool isHighlightFriendlyColor(const QColor &color);

double highlightOpacity();

// 文字测量（渲染与包围盒共用同一套字体/行高规则）
QFont textFont(const Object &obj);
QSizeF measureText(const Object &obj);
QRectF textBBox(const Object &obj);
QRectF plateRect(const Object &obj);
QRectF visualBBox(const Object &obj);

// 绘制：p 需已映射到图像坐标系
void paintObject(QPainter &p, const Object &obj);
void paintScene(QPainter &p, const Scene &scene);
// 将对象烧录进整张图（返回新图，不修改 base）
QImage renderScene(const QImage &base, const Scene &scene);

// 交互辅助
int hitTest(const Scene &scene, const QPointF &pt, double tolerance);
bool validObject(const Object &obj);
void translateObject(Object &obj, const QPointF &delta);
void scaleObject(Object &obj, const QRectF &fromBox, const QRectF &toBox);
// 橡皮擦：笔迹局部擦除并按连续段拆分；形状/箭头/文字碰到包围盒整体删除。
// nextId 用于给拆分出的新笔迹段分配 id。返回是否有变更。
bool eraseAt(Scene &scene, const QPointF &pt, double radius, int *nextId, int *selectedId = nullptr);

} // namespace Annotation

#endif // CORE_ANNOTATION_H
