/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/annotation.h"

#include <QPainter>
#include <QtTest/QtTest>
#include <cmath>

using namespace Annotation;

namespace {

QImage whiteImage(int w, int h)
{
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(Qt::white);
    return img;
}

Object makeShape(int id, Tool tool, const QRectF &rect, const QColor &color,
                 double width = 4.0, FillMode fill = FillMode::None)
{
    Object o;
    o.id = id;
    o.tool = tool;
    o.rect = rect;
    o.color = color;
    o.width = width;
    o.fill = fill;
    return o;
}

Object makeStroke(int id, Tool tool, const QVector<QPointF> &pts, const QColor &color, double width = 8.0)
{
    Object o;
    o.id = id;
    o.tool = tool;
    o.color = color;
    o.width = width;
    o.points = pts;
    return o;
}

Object makeText(int id, const QPointF &pos, const QString &text, double size = 30.0,
                const QColor &color = Qt::black, bool plate = false)
{
    Object o;
    o.id = id;
    o.tool = Tool::Text;
    o.color = color;
    o.text = text;
    o.textPos = pos;
    o.fontSize = size;
    o.bold = true;
    o.plate = plate;
    return o;
}

QVector<QPointF> horizontalPoints(double x0, double x1, double step, double y)
{
    QVector<QPointF> pts;
    for (double x = x0; x <= x1 + 0.001; x += step)
        pts.append(QPointF(x, y));
    return pts;
}

bool hasDarkPixel(const QImage &img, const QRect &r, int threshold = 110)
{
    for (int y = r.top(); y <= r.bottom(); ++y) {
        for (int x = r.left(); x <= r.right(); ++x) {
            if (qGray(img.pixel(x, y)) < threshold)
                return true;
        }
    }
    return false;
}

} // namespace

class TestAnnotation : public QObject
{
    Q_OBJECT
private slots:
    void toolMetadata();
    void brushAndShapesRender();
    void highlightIsTranslucent();
    void textMeasurementAndPlate();
    void hitTestReturnsTopmost();
    void translateAndScale();
    void eraseSplitsStrokeAndDeletesShape();
    void renderSceneKeepsBasePixels();
    void validObjectRules();
};

void TestAnnotation::toolMetadata()
{
    QCOMPARE(drawingTools().size(), 10);
    for (Tool t : drawingTools())
        QVERIFY(!toolName(t).isEmpty());
    QVERIFY(isShape(Tool::Rect) && isShape(Tool::RoundRect) && isShape(Tool::Ellipse));
    QVERIFY(!isShape(Tool::Text) && !isShape(Tool::Brush));
    QVERIFY(isStrokeTool(Tool::Brush) && isStrokeTool(Tool::Highlight));
    QVERIFY(!isStrokeTool(Tool::Line));
    QVERIFY(isHighlightFriendlyColor(QColor(0xFF, 0xD4, 0x3B)));
    QVERIFY(!isHighlightFriendlyColor(QColor(0xF2, 0x55, 0x5A)));
    QVERIFY(highlightOpacity() > 0.2 && highlightOpacity() < 0.8);
    QVERIFY(toolHint(Tool::Eraser).contains(QStringLiteral("擦除")));
}

void TestAnnotation::brushAndShapesRender()
{
    const QImage base = whiteImage(240, 160);
    Scene scene;
    scene.append(makeShape(1, Tool::Rect, QRectF(20, 20, 80, 60), Qt::red, 6, FillMode::None));
    scene.append(makeShape(2, Tool::Ellipse, QRectF(120, 20, 80, 60), Qt::green, 4, FillMode::Solid));
    Object line;
    line.id = 3;
    line.tool = Tool::Line;
    line.color = Qt::blue;
    line.width = 6;
    line.p1 = QPointF(20, 120);
    line.p2 = QPointF(200, 120);
    scene.append(line);
    Object arrow = line;
    arrow.id = 4;
    arrow.tool = Tool::Arrow;
    arrow.p1 = QPointF(20, 140);
    arrow.p2 = QPointF(200, 140);
    scene.append(arrow);
    scene.append(makeStroke(5, Tool::Brush, {QPointF(30, 20), QPointF(60, 40), QPointF(90, 20)}, Qt::magenta, 8));

    const QImage out = renderScene(base, scene);
    QCOMPARE(out.size(), base.size());

    // 矩形仅描边：边线上红，内部仍是白
    const QColor onEdge = out.pixelColor(20, 50);
    QVERIFY(onEdge.red() > 180 && onEdge.green() < 100);
    QVERIFY(out.pixelColor(60, 50).green() > 220 && out.pixelColor(60, 50).red() > 220);

    // 椭圆纯填充：中心为绿
    const QColor center = out.pixelColor(160, 50);
    QVERIFY(center.green() > 100 && center.red() < 100 && center.blue() < 100);

    // 直线 / 箭头：蓝色
    QVERIFY(out.pixelColor(110, 120).blue() > 180 && out.pixelColor(110, 120).red() < 100);
    QVERIFY(out.pixelColor(110, 140).blue() > 180 && out.pixelColor(110, 140).red() < 100);
    // 箭头头部附近（靠近终点）有蓝色像素
    bool arrowHead = false;
    for (int x = 180; x <= 205; ++x)
        for (int y = 128; y <= 152; ++y)
            if (out.pixelColor(x, y).blue() > 150 && out.pixelColor(x, y).red() < 140)
                arrowHead = true;
    QVERIFY(arrowHead);

    // 画笔曲线经过 (60,40) 附近有洋红像素
    bool brushHit = false;
    for (int x = 52; x <= 68; ++x)
        for (int y = 32; y <= 48; ++y) {
            const QColor c = out.pixelColor(x, y);
            if (c.red() > 180 && c.blue() > 180 && c.green() < 140)
                brushHit = true;
        }
    QVERIFY(brushHit);

    // 原 base 不被修改
    QCOMPARE(base.pixelColor(20, 50), QColor(Qt::white));
}

void TestAnnotation::highlightIsTranslucent()
{
    const QImage base = whiteImage(240, 120);
    Scene scene;
    scene.append(makeStroke(1, Tool::Highlight, {QPointF(30, 60), QPointF(210, 60)},
                            QColor(0xFF, 0xD4, 0x3B), 24));
    const QImage out = renderScene(base, scene);
    const QColor c = out.pixelColor(120, 60);
    // 紫色（高亮）叠在白底上应被冲淡：蓝通道明显高于纯高亮色，但低于纯白
    QVERIFY2(c.red() > 235, "red should stay high");
    QVERIFY2(c.blue() > 120 && c.blue() < 235, "blue should be between highlight color and white");
    QVERIFY2(c.green() > 200, "green should stay high");

    // 同位置用普通画笔应是接近不透明的亮黄
    Scene opaque;
    opaque.append(makeStroke(1, Tool::Brush, {QPointF(30, 60), QPointF(210, 60)},
                             QColor(0xFF, 0xD4, 0x3B), 24));
    const QColor oc = renderScene(base, opaque).pixelColor(120, 60);
    QVERIFY(oc.blue() < 90);
    QVERIFY(oc.blue() < c.blue());
}

void TestAnnotation::textMeasurementAndPlate()
{
    Object one = makeText(1, QPointF(20, 30), QStringLiteral("Hello"), 30);
    const QSizeF m1 = measureText(one);
    QVERIFY(m1.width() > 30.0);
    QVERIFY(m1.height() > 20.0);
    const QRectF tb = textBBox(one);
    QCOMPARE(tb.topLeft(), QPointF(20, 30));
    QVERIFY(qAbs(tb.width() - m1.width()) < 0.01);

    Object multi = makeText(2, QPointF(20, 30), QStringLiteral("A\nB\nC"), 30);
    QVERIFY(measureText(multi).height() > measureText(one).height() * 2.0);

    Object plate = one;
    plate.plate = true;
    const QRectF pr = plateRect(plate);
    QVERIFY(pr.contains(tb));
    QVERIFY(pr.width() > tb.width() + 8);
    QVERIFY(visualBBox(plate).contains(tb));

    // 文字渲染出深色像素
    Object dark = makeText(3, QPointF(20, 20), QStringLiteral("TEST"), 40, Qt::black, false);
    const QImage out = renderScene(whiteImage(200, 100), Scene{dark});
    QVERIFY(hasDarkPixel(out, QRect(18, 18, 120, 50)));

    // 文字底片：白字 + 底片，在白底上出现深色底片与白字
    Object bubble = makeText(4, QPointF(20, 20), QStringLiteral("NOTE"), 32, Qt::white, true);
    const QImage plateOut = renderScene(whiteImage(200, 100), Scene{bubble});
    const QRectF bb = plateRect(bubble);
    const QColor corner = plateOut.pixelColor(qRound(bb.left() + 4), qRound(bb.top() + bb.height() / 2));
    QVERIFY2(qGray(corner.rgb()) < 140, "plate background should be dark under light text");
}

void TestAnnotation::hitTestReturnsTopmost()
{
    Scene scene;
    scene.append(makeShape(1, Tool::Rect, QRectF(10, 10, 100, 100), Qt::red));
    scene.append(makeShape(2, Tool::Rect, QRectF(40, 40, 100, 100), Qt::blue));
    scene.append(makeText(3, QPointF(160, 10), QStringLiteral("Note"), 20, Qt::black, false));
    QCOMPARE(hitTest(scene, QPointF(60, 60), 0), 2);
    QCOMPARE(hitTest(scene, QPointF(20, 20), 0), 1);
    // 视觉包围盒包含描边与容差：矩形 (10,10,100,100) 外扩后从 (4,4) 开始，(0,0) 才在外部
    QCOMPARE(hitTest(scene, QPointF(0, 0), 0), -1);
    QCOMPARE(hitTest(scene, QPointF(170, 20), 0), 3);
    QCOMPARE(hitTest(scene, QPointF(500, 500), 0), -1);
}

void TestAnnotation::translateAndScale()
{
    Object rect = makeShape(1, Tool::Rect, QRectF(10, 20, 100, 60), Qt::red);
    translateObject(rect, QPointF(15, -5));
    QCOMPARE(rect.rect, QRectF(25, 15, 100, 60));

    Object brush = makeStroke(2, Tool::Brush, {QPointF(0, 0), QPointF(10, 10)}, Qt::red, 4);
    translateObject(brush, QPointF(5, 6));
    QCOMPARE(brush.points.first(), QPointF(5, 6));
    QCOMPARE(brush.points.last(), QPointF(15, 16));

    Object text = makeText(3, QPointF(100, 50), QStringLiteral("hi"));
    translateObject(text, QPointF(-20, 30));
    QCOMPARE(text.textPos, QPointF(80, 80));

    const QRectF from(0, 0, 100, 50);
    const QRectF to(0, 0, 200, 100);
    Object rect2 = makeShape(4, Tool::Rect, QRectF(10, 10, 50, 30), Qt::red);
    scaleObject(rect2, from, to);
    QCOMPARE(rect2.rect, QRectF(20, 20, 100, 60));

    Object brush2 = makeStroke(5, Tool::Brush, {QPointF(10, 10), QPointF(50, 25)}, Qt::red, 4);
    scaleObject(brush2, from, to);
    QCOMPARE(brush2.points.first(), QPointF(20, 20));
    QCOMPARE(brush2.points.last(), QPointF(100, 50));

    Object text2 = makeText(6, QPointF(20, 10), QStringLiteral("hi"), 20);
    scaleObject(text2, from, to);
    QVERIFY(qAbs(text2.fontSize - 40.0) < 0.01);
    QCOMPARE(text2.textPos, QPointF(40, 20));

    Object line = makeShape(7, Tool::Line, QRectF(), Qt::red);
    line.p1 = QPointF(10, 10);
    line.p2 = QPointF(50, 25);
    scaleObject(line, from, to);
    QCOMPARE(line.p1, QPointF(20, 20));
    QCOMPARE(line.p2, QPointF(100, 50));
}

void TestAnnotation::eraseSplitsStrokeAndDeletesShape()
{
    Scene scene;
    scene.append(makeStroke(1, Tool::Brush, horizontalPoints(20, 220, 20, 100), Qt::red, 8));
    scene.append(makeShape(2, Tool::Rect, QRectF(20, 20, 60, 40), Qt::red, 4));
    scene.append(makeText(3, QPointF(150, 20), QStringLiteral("HI"), 20, Qt::black, false));
    scene.append(makeStroke(4, Tool::Highlight, horizontalPoints(20, 220, 20, 170), QColor(255, 212, 59), 12));

    int nextId = 10;
    int selected = 1;
    // 擦笔迹中点 → 拆成两段
    QVERIFY(eraseAt(scene, QPointF(120, 100), 15, &nextId, &selected));
    QCOMPARE(scene.size(), 5);
    QCOMPARE(selected, -1);
    int brushCount = 0;
    int leftPts = 0, rightPts = 0;
    for (const Object &o : scene) {
        if (o.tool == Tool::Brush) {
            ++brushCount;
            if (o.points.first().x() < 120) leftPts = o.points.size();
            else rightPts = o.points.size();
            // 没有任何点落在擦除圆内
            for (const QPointF &p : o.points)
                QVERIFY(std::hypot(p.x() - 120, p.y() - 100) > 15.0);
        }
    }
    QCOMPARE(brushCount, 2);
    QCOMPARE(leftPts, 5);
    QCOMPARE(rightPts, 5);
    QVERIFY(nextId > 10);

    // 擦高亮笔迹中点 → 同样拆分
    QVERIFY(eraseAt(scene, QPointF(120, 170), 20, &nextId, nullptr));
    int hlCount = 0;
    for (const Object &o : scene)
        if (o.tool == Tool::Highlight) ++hlCount;
    QCOMPARE(hlCount, 2);

    // 擦矩形 → 整体删除
    const int before = scene.size();
    QVERIFY(eraseAt(scene, QPointF(50, 40), 10, &nextId, nullptr));
    QCOMPARE(scene.size(), before - 1);
    bool hasRect = false;
    for (const Object &o : scene)
        if (o.tool == Tool::Rect) hasRect = true;
    QVERIFY(!hasRect);

    // 擦文字 → 整体删除
    const int beforeText = scene.size();
    QVERIFY(eraseAt(scene, QPointF(165, 30), 12, &nextId, nullptr));
    QCOMPARE(scene.size(), beforeText - 1);
    bool hasText = false;
    for (const Object &o : scene)
        if (o.tool == Tool::Text) hasText = true;
    QVERIFY(!hasText);

    // 远离任何对象 → 无变化
    const int stable = scene.size();
    QVERIFY(!eraseAt(scene, QPointF(390, 280), 8, &nextId, nullptr));
    QCOMPARE(scene.size(), stable);
}

void TestAnnotation::renderSceneKeepsBasePixels()
{
    const QImage base = whiteImage(64, 48);
    QCOMPARE(renderScene(base, Scene{}), base);

    Scene scene;
    scene.append(makeShape(1, Tool::Ellipse, QRectF(10, 10, 30, 20), Qt::red, 4, FillMode::Both));
    const QImage out = renderScene(base, scene);
    QVERIFY(out != base);
    // base 未被修改
    QCOMPARE(base.pixelColor(25, 20), QColor(Qt::white));
    // 输出格式保持 ARGB32
    QVERIFY(out.format() == QImage::Format_ARGB32);
}

void TestAnnotation::validObjectRules()
{
    QVERIFY(!validObject(makeStroke(1, Tool::Brush, {QPointF(1, 1)}, Qt::red)));
    QVERIFY(validObject(makeStroke(1, Tool::Brush, {QPointF(1, 1), QPointF(20, 20)}, Qt::red)));
    QVERIFY(!validObject(makeStroke(1, Tool::Highlight, {QPointF(1, 1), QPointF(5, 5)}, Qt::red)));

    Object line;
    line.id = 2;
    line.tool = Tool::Line;
    line.p1 = QPointF(0, 0);
    line.p2 = QPointF(5, 0);
    QVERIFY(!validObject(line));
    line.p2 = QPointF(40, 0);
    QVERIFY(validObject(line));

    QVERIFY(!validObject(makeShape(3, Tool::Rect, QRectF(0, 0, 4, 4), Qt::red)));
    QVERIFY(validObject(makeShape(3, Tool::Rect, QRectF(0, 0, 40, 20), Qt::red)));

    QVERIFY(!validObject(makeText(4, QPointF(0, 0), QStringLiteral("   "))));
    QVERIFY(validObject(makeText(4, QPointF(0, 0), QStringLiteral("ok"))));
}

QObject *g_tAnnotation = new TestAnnotation();
#include "test_annotation.moc"
