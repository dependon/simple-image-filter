/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 标注交互画布：显示底图 + 标注对象，支持 10 种工具（选择/画笔/高亮笔/橡皮擦/
 * 直线/箭头/矩形/圆角矩形/椭圆/文字）、选中移动缩放删除、文字内联输入、对象级撤销重做。
 */
#ifndef UI_ANNOTATIONVIEW_H
#define UI_ANNOTATIONVIEW_H

#include "core/annotation.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>

class QPlainTextEdit;
class QKeyEvent;
class QMouseEvent;

class AnnotationView : public QWidget
{
    Q_OBJECT
public:
    explicit AnnotationView(QWidget *parent = nullptr);

    void setImage(const QImage &image);      // 开启 / 重置标注会话
    void resetBase(const QImage &image) { setImage(image); }
    QImage baseImage() const { return m_base; }
    bool hasImage() const { return !m_base.isNull(); }

    const Annotation::Scene &objects() const { return m_objects; }
    int selectedId() const { return m_selectedId; }
    Annotation::Tool tool() const { return m_tool; }
    QColor currentColor() const;
    int displayWidth() const;
    int eraserSize() const { return m_eraserSize; }
    Annotation::FillMode currentFill() const;
    int displayTextSize() const;
    bool textBold() const;
    bool textPlate() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int historyCount() const { return m_undo.size(); }
    bool isEditingText() const { return m_editing; }
    const Annotation::Object *selectedObject() const;

    QImage mergedImage() const;              // base + 全部对象烧录后的整图
    QRectF imageRect() const;                // 图像在控件内的显示区域（控件坐标）

    // 几何 / 命中辅助（供交互与测试使用）
    double viewScale() const;                // 控件像素 / 图像像素
    QPointF widgetToImage(const QPointF &widgetPos) const;
    QPointF imageToWidget(const QPointF &imagePos) const;
    int hitTestAt(const QPointF &imagePos) const;
    int handleAt(const QPointF &widgetPos) const;   // 0..3 四角手柄，4 删除按钮，-1 无
    QRectF selectedWidgetBox() const;
    QRectF selectionBox() const;
    QPlainTextEdit *textEditor() const { return m_textEdit; }

    // 测试辅助：直接添加对象（入历史，不走鼠标）
    bool addObjectForTest(const Annotation::Object &obj);

public slots:
    void setTool(Annotation::Tool tool);
    void setColor(const QColor &color);
    void setWidth(int px);
    void setEraserSize(int px);
    void setFill(Annotation::FillMode fill);
    void setTextSize(int px);
    void setTextBold(bool bold);
    void setTextPlate(bool plate);
    void selectObject(int id);
    void deleteObject(int id);
    void deleteSelected();
    void clearObjects();
    void undo();
    void redo();
    bool commitPendingText();
    void cancelPendingText();

signals:
    void stateChanged();
    void historyChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    struct Snapshot {
        Annotation::Scene objects;
    };
    enum class DragMode { None, Move, Scale, Erase };
    struct DragState {
        DragMode mode = DragMode::None;
        int id = -1;
        int handle = -1;
        QPointF startImage;
        Annotation::Object orig;
        QRectF origBox;
        Snapshot before;
        bool changed = false;
    };

    Annotation::Object *findById(int id);
    const Annotation::Object *findById(int id) const;
    bool objectExists(int id) const;
    void pushUndo(const Snapshot &before);
    void ensureBaseCache(const QSize &target);
    void updateCursor();
    void drawSelectionOverlay(QPainter &p);
    void beginTextEdit(const QPointF &imagePos, int existingId);
    void endTextEditUi();
    void adjustTextEditorSize();

    QImage m_base;
    mutable QImage m_baseCache;
    Annotation::Scene m_objects;
    int m_selectedId = -1;
    int m_nextId = 1;

    Annotation::Tool m_tool = Annotation::Tool::Select;
    QColor m_color = QColor(0xF2, 0x55, 0x5A);
    QHash<int, int> m_widthByTool;
    int m_eraserSize = 28;
    Annotation::FillMode m_fill = Annotation::FillMode::None;
    int m_textSize = 28;
    bool m_textBold = true;
    bool m_textPlate = true;
    Annotation::Tool m_lastWidthTool = Annotation::Tool::Brush;

    Annotation::Object m_draft;
    bool m_hasDraft = false;
    bool m_pressed = false;
    QPointF m_draftStart;
    Snapshot m_drawBefore;

    DragState m_drag;
    QPointF m_hoverPos;
    bool m_hoverInside = false;

    QVector<Snapshot> m_undo;
    QVector<Snapshot> m_redo;

    QPlainTextEdit *m_textEdit = nullptr;
    bool m_editing = false;
    int m_editExistingId = -1;
    QPointF m_editImagePos;
};

#endif // UI_ANNOTATIONVIEW_H
