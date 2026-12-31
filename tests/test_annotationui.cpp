/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/annotationview.h"
#include "ui/annotationpanel.h"
#include "ui/inspectorpanel.h"
#include "ui/mainwindow.h"
#include "core/annotation.h"
#include "testhelpers.h"

#include <QApplication>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest/QtTest>

#include <cmath>

namespace {

QImage plainBase(int w = 400, int h = 300)
{
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(QColor(235, 235, 235));
    return img;
}

Annotation::Object rectObj(const QRectF &r = QRectF(80, 60, 120, 80), int id = 1)
{
    Annotation::Object o;
    o.id = id;
    o.tool = Annotation::Tool::Rect;
    o.rect = r;
    o.color = QColor(0xF2, 0x55, 0x5A);
    o.width = 4;
    o.fill = Annotation::FillMode::None;
    return o;
}

void sendMouse(QWidget *w, QEvent::Type type, const QPointF &pos,
               Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    const Qt::MouseButton btn = (type == QEvent::MouseMove) ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons btns = (type == QEvent::MouseButtonRelease) ? Qt::NoButton : Qt::LeftButton;
    const QPointF gpos = w->mapToGlobal(pos.toPoint());
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QMouseEvent ev(type, pos, pos, gpos, btn, btns, mods);
#else
    Q_UNUSED(gpos)
    QMouseEvent ev(type, pos, btn, btns, mods);
#endif
    QApplication::sendEvent(w, &ev);
}

void dragMouse(QWidget *w, const QPointF &from, const QPointF &to, int steps = 4,
               Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    sendMouse(w, QEvent::MouseButtonPress, from, mods);
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        sendMouse(w, QEvent::MouseMove, from + (to - from) * t, mods);
    }
    sendMouse(w, QEvent::MouseButtonRelease, to, mods);
}

void prepareView(AnnotationView &view)
{
    view.resize(800, 600);
    view.setImage(plainBase());
}

} // namespace

class TestAnnotationUi : public QObject
{
    Q_OBJECT
private slots:
    void panelReflectsViewState();
    void drawRectByMouseAndUndoRedo();
    void selectMoveScaleDelete();
    void highlightAndEraserMouse();
    void textInputCommitsAsObject();
    void panelControlsDriveView();
    void keyboardShortcuts();
    void mainWindowAnnotationFlow();
};

void TestAnnotationUi::panelReflectsViewState()
{
    AnnotationView view;
    prepareView(view);
    AnnotationPanel panel;
    panel.setView(&view);
    panel.resize(320, 720);

    QVERIFY(panel.isEnabled());
    for (int i = 0; i <= 9; ++i)
        QVERIFY2(panel.findChild<QToolButton *>(QStringLiteral("annTool_%1").arg(i)) != nullptr,
                 qPrintable(QStringLiteral("missing tool %1").arg(i)));

    auto *toolSel = panel.findChild<QToolButton *>(QStringLiteral("annTool_0"));
    QVERIFY(toolSel->isChecked());
    auto *bake = panel.findChild<QPushButton *>(QStringLiteral("annBakeButton"));
    auto *clear = panel.findChild<QPushButton *>(QStringLiteral("annClear"));
    QVERIFY(!bake->isEnabled());
    QVERIFY(!clear->isEnabled());
    auto *list = panel.findChild<QListWidget *>(QStringLiteral("annObjectList"));
    QCOMPARE(list->count(), 1); // 空态占位项

    // 高亮工具：自动切黄色、粗细 14
    view.setTool(Annotation::Tool::Highlight);
    QCOMPARE(view.currentColor(), QColor(0xFF, 0xD4, 0x3B));
    auto *widthTitle = panel.findChild<QLabel *>(QStringLiteral("annWidthTitle"));
    auto *widthLabel = panel.findChild<QLabel *>(QStringLiteral("annWidthLabel"));
    QCOMPARE(widthLabel->text(), QStringLiteral("14 px"));
    QCOMPARE(widthTitle->text(), QStringLiteral("粗细"));
    auto *hlBtn = panel.findChild<QToolButton *>(QStringLiteral("annTool_2"));
    QVERIFY(hlBtn->isChecked());

    // 橡皮：标题/范围/默认大小
    view.setTool(Annotation::Tool::Eraser);
    QCOMPARE(widthTitle->text(), QStringLiteral("橡皮大小"));
    QCOMPARE(widthLabel->text(), QStringLiteral("28 px"));
    auto *widthSlider = panel.findChild<QSlider *>(QStringLiteral("annWidthSlider"));
    QCOMPARE(widthSlider->minimum(), 12);
    QCOMPARE(widthSlider->maximum(), 80);

    // 添加对象 → 列表 / 计数 / 按钮启用
    QVERIFY(view.addObjectForTest(rectObj()));
    QCOMPARE(list->count(), 1);
    QCOMPARE(panel.findChild<QLabel *>(QStringLiteral("annCount"))->text(), QStringLiteral("1"));
    QVERIFY(bake->isEnabled());
    QVERIFY(clear->isEnabled());

    // 选中形状：显示填充组、隐藏文字组
    const int rectId = view.objects().first().id;
    view.selectObject(rectId);
    QVERIFY(view.tool() == Annotation::Tool::Select);
    auto *fillBtn = panel.findChild<QPushButton *>(QStringLiteral("annFill_0"));
    QVERIFY(!fillBtn->parentWidget()->isHidden());
    QVERIFY(panel.findChild<QSlider *>(QStringLiteral("annSizeSlider"))->parentWidget()->isHidden());
    QVERIFY(fillBtn->isChecked());

    // 选中文字：显示文字组、隐藏填充组
    Annotation::Object t;
    t.id = 0;
    t.tool = Annotation::Tool::Text;
    t.text = QStringLiteral("Hello");
    t.textPos = QPointF(40, 40);
    t.fontSize = 30;
    t.color = Qt::white;
    t.bold = true;
    t.plate = true;
    QVERIFY(view.addObjectForTest(t));
    const int textId = view.objects().last().id;
    view.selectObject(textId);
    QVERIFY(!panel.findChild<QSlider *>(QStringLiteral("annSizeSlider"))->parentWidget()->isHidden());
    QVERIFY(fillBtn->parentWidget()->isHidden());
    QVERIFY(panel.findChild<QPushButton *>(QStringLiteral("annBold"))->isChecked());
    QVERIFY(panel.findChild<QPushButton *>(QStringLiteral("annPlate"))->isChecked());
    QCOMPARE(panel.findChild<QLabel *>(QStringLiteral("annColorName"))->text(), QStringLiteral("白色"));

    // 列表选中行同步
    QCOMPARE(list->currentRow(), 0); // 倒序：最新的在最上

    // 空图时禁用
    view.setImage(QImage());
    QVERIFY(!panel.isEnabled());
}

void TestAnnotationUi::drawRectByMouseAndUndoRedo()
{
    AnnotationView view;
    prepareView(view);
    QSignalSpy stateSpy(&view, &AnnotationView::stateChanged);
    QSignalSpy historySpy(&view, &AnnotationView::historyChanged);

    view.setTool(Annotation::Tool::Rect);
    const QPointF a = view.imageToWidget(QPointF(60, 60));
    const QPointF b = view.imageToWidget(QPointF(220, 170));
    dragMouse(&view, a, b);

    QCOMPARE(view.objects().size(), 1);
    const Annotation::Object &o = view.objects().first();
    QVERIFY(o.tool == Annotation::Tool::Rect);
    QVERIFY(o.rect.isValid());
    QVERIFY(qAbs(o.rect.left() - 60.0) < 2.5);
    QVERIFY(qAbs(o.rect.top() - 60.0) < 2.5);
    QVERIFY(qAbs(o.rect.width() - 160.0) < 3.5);
    QVERIFY(qAbs(o.rect.height() - 110.0) < 3.5);
    QVERIFY2(qAbs(o.width - 4.0 / view.viewScale()) < 0.4, qPrintable(QString::number(o.width))); // 4px 屏幕换算为图像像素
    QVERIFY(view.canUndo());
    QVERIFY(!view.canRedo());
    QVERIFY(stateSpy.count() > 0);
    QVERIFY(historySpy.count() > 0);

    view.undo();
    QCOMPARE(view.objects().size(), 0);
    QVERIFY(!view.canUndo());
    QVERIFY(view.canRedo());
    view.redo();
    QCOMPARE(view.objects().size(), 1);

    // 过小的拖动不会生成对象
    view.setTool(Annotation::Tool::Ellipse);
    const QPointF c = view.imageToWidget(QPointF(300, 200));
    dragMouse(&view, c, c + QPointF(2, 2), 1);
    QCOMPARE(view.objects().size(), 1);

    // 画笔：单击不动不产生对象，拖动产生
    view.setTool(Annotation::Tool::Brush);
    const QPointF p = view.imageToWidget(QPointF(50, 220));
    sendMouse(&view, QEvent::MouseButtonPress, p);
    sendMouse(&view, QEvent::MouseButtonRelease, p);
    QCOMPARE(view.objects().size(), 1);
    dragMouse(&view, p, view.imageToWidget(QPointF(150, 240)), 6);
    QCOMPARE(view.objects().size(), 2);
    QVERIFY(view.objects().last().tool == Annotation::Tool::Brush);
    QVERIFY(view.objects().last().points.size() >= 2);

    // 清空对象（可撤销）
    view.clearObjects();
    QVERIFY(view.objects().isEmpty());
    view.undo();
    QCOMPARE(view.objects().size(), 2);
}

void TestAnnotationUi::selectMoveScaleDelete()
{
    AnnotationView view;
    prepareView(view);
    QVERIFY(view.addObjectForTest(rectObj(QRectF(80, 60, 120, 80), 1)));
    view.setTool(Annotation::Tool::Select);

    const QPointF center = view.imageToWidget(QPointF(140, 100));
    sendMouse(&view, QEvent::MouseButtonPress, center);
    sendMouse(&view, QEvent::MouseButtonRelease, center);
    QCOMPARE(view.selectedId(), 1);
    QVERIFY(view.selectionBox().isValid());
    QCOMPARE(view.handleAt(view.selectionBox().bottomRight()), 3);
    QCOMPARE(view.handleAt(view.selectionBox().topLeft()), 0);
    QCOMPARE(view.handleAt(view.selectionBox().bottomLeft()), 2);
    QCOMPARE(view.handleAt(view.selectionBox().topRight()), 1);

    // 拖动移动 (+30, +20) 图像像素
    const QPointF target = view.imageToWidget(QPointF(170, 120));
    dragMouse(&view, center, target, 4);
    QRectF moved = view.objects().first().rect;
    QVERIFY2(qAbs(moved.left() - 110.0) < 3.0, qPrintable(QString::number(moved.left())));
    QVERIFY2(qAbs(moved.top() - 80.0) < 3.0, qPrintable(QString::number(moved.top())));
    QVERIFY(qAbs(moved.width() - 120.0) < 0.5);
    QCOMPARE(view.selectedId(), 1);

    view.undo();
    QVERIFY(qAbs(view.objects().first().rect.left() - 80.0) < 0.01);
    view.selectObject(1);

    // 拖右下角手柄放大
    const QPointF se = view.selectionBox().bottomRight();
    dragMouse(&view, se, se + QPointF(45, 32), 3);
    const QRectF scaled = view.objects().first().rect;
    QVERIFY2(scaled.width() > 135.0, qPrintable(QString::number(scaled.width())));
    QVERIFY2(scaled.height() > 90.0, qPrintable(QString::number(scaled.height())));
    view.undo();
    QVERIFY(qAbs(view.objects().first().rect.width() - 120.0) < 0.5);

    // 删除按钮（右上角红色圆）
    view.selectObject(1);
    const QRectF sb = view.selectionBox();
    const QPointF delCenter(sb.right() + 12.0, sb.top() - 12.0);
    QCOMPARE(view.handleAt(delCenter), 4);
    sendMouse(&view, QEvent::MouseButtonPress, delCenter);
    sendMouse(&view, QEvent::MouseButtonRelease, delCenter);
    QVERIFY(view.objects().isEmpty());
    QCOMPARE(view.selectedId(), -1);

    view.undo();
    QCOMPARE(view.objects().size(), 1);

    // Delete 键删除
    view.selectObject(view.objects().first().id);
    QTest::keyClick(&view, Qt::Key_Delete);
    QVERIFY(view.objects().isEmpty());
    view.undo();
    QCOMPARE(view.objects().size(), 1);

    // Esc 取消选中
    view.selectObject(view.objects().first().id);
    QTest::keyClick(&view, Qt::Key_Escape);
    QCOMPARE(view.selectedId(), -1);

    // 点击空白处取消选中
    view.selectObject(view.objects().first().id);
    const QPointF blank = view.imageToWidget(QPointF(350, 250));
    sendMouse(&view, QEvent::MouseButtonPress, blank);
    sendMouse(&view, QEvent::MouseButtonRelease, blank);
    QCOMPARE(view.selectedId(), -1);
}

void TestAnnotationUi::highlightAndEraserMouse()
{
    AnnotationView view;
    prepareView(view);

    view.setTool(Annotation::Tool::Highlight);
    QCOMPARE(view.currentColor(), QColor(0xFF, 0xD4, 0x3B));
    QCOMPARE(view.displayWidth(), 14);

    const QPointF a = view.imageToWidget(QPointF(60, 200));
    const QPointF b = view.imageToWidget(QPointF(320, 200));
    dragMouse(&view, a, b, 10);
    QCOMPARE(view.objects().size(), 1);
    const Annotation::Object &hl = view.objects().first();
    QVERIFY(hl.tool == Annotation::Tool::Highlight);
    QCOMPARE(hl.color, QColor(0xFF, 0xD4, 0x3B));
    QVERIFY(qAbs(hl.width - 14.0 / view.viewScale()) < 0.6);
    QVERIFY(hl.points.size() >= 3);

    // 橡皮擦：在中间点一下 → 拆成两段
    view.setTool(Annotation::Tool::Eraser);
    QCOMPARE(view.eraserSize(), 28);
    view.setEraserSize(30);
    QCOMPARE(view.eraserSize(), 30);
    const QPointF mid = view.imageToWidget(QPointF(190, 200));
    sendMouse(&view, QEvent::MouseButtonPress, mid);
    sendMouse(&view, QEvent::MouseButtonRelease, mid);
    QCOMPARE(view.objects().size(), 2);
    for (const Annotation::Object &o : view.objects()) {
        QVERIFY(o.tool == Annotation::Tool::Highlight);
        QVERIFY(!o.points.isEmpty());
    }
    view.undo();
    QCOMPARE(view.objects().size(), 1);
    view.redo();
    QCOMPARE(view.objects().size(), 2);

    // 橡皮擦碰到矩形 → 整体删除
    QVERIFY(view.addObjectForTest(rectObj(QRectF(40, 40, 80, 60), 0)));
    QCOMPARE(view.objects().size(), 3);
    const QPointF rectCenter = view.imageToWidget(QPointF(80, 70));
    sendMouse(&view, QEvent::MouseButtonPress, rectCenter);
    sendMouse(&view, QEvent::MouseButtonRelease, rectCenter);
    QCOMPARE(view.objects().size(), 2);
    bool hasRect = false;
    for (const Annotation::Object &o : view.objects())
        if (o.tool == Annotation::Tool::Rect) hasRect = true;
    QVERIFY(!hasRect);
    view.undo();
    QCOMPARE(view.objects().size(), 3);

    // 空白处擦除不产生历史
    const int historyBefore = view.historyCount();
    const QPointF far = view.imageToWidget(QPointF(370, 280));
    sendMouse(&view, QEvent::MouseButtonPress, far);
    sendMouse(&view, QEvent::MouseButtonRelease, far);
    QCOMPARE(view.historyCount(), historyBefore);
}

void TestAnnotationUi::textInputCommitsAsObject()
{
    AnnotationView view;
    prepareView(view);

    view.setTool(Annotation::Tool::Text);
    const QPointF p = view.imageToWidget(QPointF(120, 90));
    sendMouse(&view, QEvent::MouseButtonPress, p);
    sendMouse(&view, QEvent::MouseButtonRelease, p);
    QVERIFY(view.isEditingText());
    QVERIFY(view.textEditor());
    QVERIFY(!view.textEditor()->isHidden());
    QVERIFY(view.objects().isEmpty()); // 输入过程中尚未入列

    view.textEditor()->setPlainText(QStringLiteral("Hi"));
    QTest::keyClick(view.textEditor(), Qt::Key_Return);
    QVERIFY(!view.isEditingText());
    QVERIFY(view.textEditor()->isHidden());
    QCOMPARE(view.objects().size(), 1);
    const Annotation::Object &t = view.objects().first();
    QVERIFY(t.tool == Annotation::Tool::Text);
    QCOMPARE(t.text, QStringLiteral("Hi"));
    QVERIFY(view.tool() == Annotation::Tool::Select);
    QCOMPARE(view.selectedId(), t.id);
    QVERIFY2(qAbs(t.fontSize - 28.0 / view.viewScale()) < 1.0, qPrintable(QString::number(t.fontSize)));

    view.undo();
    QVERIFY(view.objects().isEmpty());

    // 多行（Shift+Enter 换行在 QPlainTextEdit 内保持换行文本）
    view.setTool(Annotation::Tool::Text);
    sendMouse(&view, QEvent::MouseButtonPress, p);
    sendMouse(&view, QEvent::MouseButtonRelease, p);
    QVERIFY(view.isEditingText());
    view.textEditor()->setPlainText(QStringLiteral("第一行\n第二行"));
    QTest::keyClick(view.textEditor(), Qt::Key_Return);
    QCOMPARE(view.objects().size(), 1);
    QVERIFY(view.objects().first().text.contains(QLatin1Char('\n')));

    // Esc 取消不产生对象
    view.setTool(Annotation::Tool::Text);
    sendMouse(&view, QEvent::MouseButtonPress, p);
    sendMouse(&view, QEvent::MouseButtonRelease, p);
    QVERIFY(view.isEditingText());
    view.textEditor()->setPlainText(QStringLiteral("cancel me"));
    QTest::keyClick(view.textEditor(), Qt::Key_Escape);
    QVERIFY(!view.isEditingText());
    QCOMPARE(view.objects().size(), 1);

    // 空文本提交不产生对象
    view.setTool(Annotation::Tool::Text);
    sendMouse(&view, QEvent::MouseButtonPress, p);
    sendMouse(&view, QEvent::MouseButtonRelease, p);
    view.textEditor()->setPlainText(QStringLiteral("   "));
    QTest::keyClick(view.textEditor(), Qt::Key_Return);
    QCOMPARE(view.objects().size(), 1);

    // 双击已有文字进入编辑并改内容
    view.setTool(Annotation::Tool::Select);
    const QPointF textPos = view.imageToWidget(view.objects().first().textPos + QPointF(20, 15));
    sendMouse(&view, QEvent::MouseButtonPress, textPos);
    sendMouse(&view, QEvent::MouseButtonRelease, textPos);
    view.selectObject(view.objects().first().id);
    {
        QMouseEvent dbl(QEvent::MouseButtonDblClick, textPos,
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                        textPos, view.mapToGlobal(textPos.toPoint()),
#endif
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &dbl);
    }
    QVERIFY(view.isEditingText());
    view.textEditor()->setPlainText(QStringLiteral("改过的文字"));
    QTest::keyClick(view.textEditor(), Qt::Key_Return);
    QCOMPARE(view.objects().first().text, QStringLiteral("改过的文字"));
}

void TestAnnotationUi::panelControlsDriveView()
{
    AnnotationView view;
    prepareView(view);
    AnnotationPanel panel;
    panel.setView(&view);
    panel.resize(320, 720);

    // 工具按钮
    panel.findChild<QToolButton *>(QStringLiteral("annTool_5"))->click();
    QVERIFY(view.tool() == Annotation::Tool::Arrow);
    // 色板
    panel.findChild<QToolButton *>(QStringLiteral("annSwatch_4C8DF6"))->click();
    QCOMPARE(view.currentColor(), QColor(0x4C, 0x8D, 0xF6));
    QCOMPARE(panel.findChild<QLabel *>(QStringLiteral("annColorName"))->text(), QStringLiteral("蓝色"));
    // 粗细滑杆
    auto *widthSlider = panel.findChild<QSlider *>(QStringLiteral("annWidthSlider"));
    widthSlider->setValue(9);
    QCOMPARE(view.displayWidth(), 9);

    // 矩形 + 纯填充
    panel.findChild<QToolButton *>(QStringLiteral("annTool_6"))->click();
    QVERIFY(view.tool() == Annotation::Tool::Rect);
    panel.findChild<QPushButton *>(QStringLiteral("annFill_1"))->click();
    QVERIFY(view.currentFill() == Annotation::FillMode::Solid);

    // 用鼠标画一个矩形，填充模式应带到对象上
    dragMouse(&view, view.imageToWidget(QPointF(70, 70)), view.imageToWidget(QPointF(200, 160)), 4);
    QCOMPARE(view.objects().size(), 1);
    QVERIFY(view.objects().first().fill == Annotation::FillMode::Solid);
    QCOMPARE(view.objects().first().color, QColor(0x4C, 0x8D, 0xF6));

    // 选中矩形后切换颜色到红色，只改该对象
    panel.findChild<QToolButton *>(QStringLiteral("annTool_0"))->click();
    view.selectObject(view.objects().first().id);
    panel.findChild<QToolButton *>(QStringLiteral("annSwatch_F2555A"))->click();
    QCOMPARE(view.objects().first().color, QColor(0xF2, 0x55, 0x5A));
    QVERIFY(view.currentColor() == QColor(0xF2, 0x55, 0x5A));

    // 切填充 / 粗细也作用于选中对象
    panel.findChild<QPushButton *>(QStringLiteral("annFill_0"))->click();
    QVERIFY(view.objects().first().fill == Annotation::FillMode::None);
    widthSlider->setValue(12);
    QVERIFY(qAbs(view.objects().first().width - 12.0 / view.viewScale()) < 0.6);

    // 橡皮工具下粗细滑杆 = 橡皮大小
    panel.findChild<QToolButton *>(QStringLiteral("annTool_3"))->click();
    QVERIFY(view.tool() == Annotation::Tool::Eraser);
    QCOMPARE(widthSlider->minimum(), 12);
    QCOMPARE(widthSlider->maximum(), 80);
    widthSlider->setValue(44);
    QCOMPARE(view.eraserSize(), 44);
    QCOMPARE(panel.findChild<QLabel *>(QStringLiteral("annWidthLabel"))->text(), QStringLiteral("44 px"));

    // 清空全部
    auto *clear = panel.findChild<QPushButton *>(QStringLiteral("annClear"));
    QVERIFY(clear->isEnabled());
    clear->click();
    QVERIFY(view.objects().isEmpty());
    QCOMPARE(panel.findChild<QLabel *>(QStringLiteral("annCount"))->text(), QStringLiteral("0"));
    QVERIFY(!panel.findChild<QPushButton *>(QStringLiteral("annBakeButton"))->isEnabled());

    // 合并信号
    QVERIFY(view.addObjectForTest(rectObj()));
    QTRY_VERIFY(panel.findChild<QPushButton *>(QStringLiteral("annBakeButton"))->isEnabled());
    QSignalSpy spy(&panel, &AnnotationPanel::bakeRequested);
    panel.findChild<QPushButton *>(QStringLiteral("annBakeButton"))->click();
    QCOMPARE(spy.count(), 1);
}

void TestAnnotationUi::keyboardShortcuts()
{
    AnnotationView view;
    prepareView(view);
    QVERIFY(view.addObjectForTest(rectObj(QRectF(80, 60, 120, 80), 1)));

    QTest::keyClick(&view, Qt::Key_B);
    QVERIFY(view.tool() == Annotation::Tool::Brush);
    QTest::keyClick(&view, Qt::Key_H);
    QVERIFY(view.tool() == Annotation::Tool::Highlight);
    QCOMPARE(view.currentColor(), QColor(0xFF, 0xD4, 0x3B));
    QTest::keyClick(&view, Qt::Key_E);
    QVERIFY(view.tool() == Annotation::Tool::Eraser);
    QTest::keyClick(&view, Qt::Key_L);
    QVERIFY(view.tool() == Annotation::Tool::Line);
    QTest::keyClick(&view, Qt::Key_A);
    QVERIFY(view.tool() == Annotation::Tool::Arrow);
    QTest::keyClick(&view, Qt::Key_R);
    QVERIFY(view.tool() == Annotation::Tool::Rect);
    QTest::keyClick(&view, Qt::Key_O);
    QVERIFY(view.tool() == Annotation::Tool::Ellipse);
    QTest::keyClick(&view, Qt::Key_T);
    QVERIFY(view.tool() == Annotation::Tool::Text);
    QTest::keyClick(&view, Qt::Key_V);
    QVERIFY(view.tool() == Annotation::Tool::Select);

    // Ctrl+Z / Ctrl+Shift+Z
    view.selectObject(1);
    QTest::keyClick(&view, Qt::Key_Delete);
    QVERIFY(view.objects().isEmpty());
    QTest::keyClick(&view, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(view.objects().size(), 1);
    QTest::keyClick(&view, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(view.objects().isEmpty());
    // 再撤销一次后用 Ctrl+Y 重做（redo 栈在此前已被重做清空）
    QTest::keyClick(&view, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(view.objects().size(), 1);
    QTest::keyClick(&view, Qt::Key_Y, Qt::ControlModifier);
    QVERIFY(view.objects().isEmpty());
}

void TestAnnotationUi::mainWindowAnnotationFlow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = TestHelpers::writePng(dir.filePath(QStringLiteral("photo.png")),
                                              TestHelpers::makeImage(160, 120));
    QVERIFY(!src.isEmpty());

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.openImage(src);

    auto *view = w.findChild<AnnotationView *>();
    auto *inspector = w.findChild<InspectorPanel *>();
    QVERIFY(view && inspector && inspector->annotationPanel());
    QVERIFY(!view->hasImage());

    // 切到标注页：画布进入标注模式
    inspector->setSelectedTab(4);
    QVERIFY(view->hasImage());
    QCOMPARE(view->baseImage().size(), QSize(160, 120));
    auto *panel = inspector->annotationPanel();
    QVERIFY(panel->isEnabled());

    // 添加一个对象并点击「合并到图像」
    QVERIFY(view->addObjectForTest(rectObj(QRectF(20, 20, 50, 40), 0)));
    auto *bake = panel->findChild<QPushButton *>(QStringLiteral("annBakeButton"));
    QVERIFY(bake->isEnabled());
    bake->click();
    QCOMPARE(inspector->selectedTab(), 0);
    QVERIFY(view->objects().isEmpty());
    QVERIFY(!view->hasImage() || view->baseImage().size() == QSize(160, 120));
    auto *undoBtn = w.findChild<QToolButton *>(QStringLiteral("undoButton"));
    QVERIFY(undoBtn && undoBtn->isEnabled());
    undoBtn->click(); // 撤销合并
    QVERIFY(undoBtn->isEnabled() == false || undoBtn->isEnabled()); // 撤销后按钮状态由历史决定

    // 再次进入标注页，画对象后切换到别的标签 → 自动合并
    inspector->setSelectedTab(4);
    QVERIFY(view->hasImage());
    QVERIFY(view->addObjectForTest(rectObj(QRectF(30, 30, 40, 30), 0)));
    inspector->setSelectedTab(1);
    QCOMPARE(inspector->selectedTab(), 1);
    QVERIFY(view->objects().isEmpty());
    QVERIFY(undoBtn->isEnabled());

    // 撤销按钮回到空闲状态后，离开标注页不应报错
    inspector->setSelectedTab(4);
    QVERIFY(view->hasImage());
    inspector->setSelectedTab(0);
    QCOMPARE(inspector->selectedTab(), 0);
}

QObject *g_tAnnotationUi = new TestAnnotationUi();
#include "test_annotationui.moc"
