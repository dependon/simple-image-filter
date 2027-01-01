/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 新版主窗口：标题栏 + 左侧工具轨 + 中央画布 + 右侧属性面板 + 底部状态栏。
 */
#ifndef UI_MAINWINDOW_H
#define UI_MAINWINDOW_H

#include "core/filterpipeline.h"
#include "core/cropgeometry.h"

#include <QImage>
#include <QPoint>
#include <QString>
#include <QWidget>

class CanvasWidget;
class InspectorPanel;
class UndoController;
class AnnotationView;
class QButtonGroup;
class QLabel;
class QStackedLayout;
class QToolButton;
class QTimer;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void openImage(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void buildUi();
    void bindShortcuts();
    void setEditingEnabled(bool enabled);
    void onUndoImageChanged(const QImage &image, const QString &label);
    void onFilterResult(int taskId, const QImage &image);
    void commitImage(const QImage &after, const QString &label);
    void pushUndo(const QImage &before, const QImage &after, const QString &label);
    void endEditSession();
    void flushInspectorSession();
    void showToast(const QString &text, bool error = false);
    void updateHeader();
    void updateStatus();
    void openFileDialog();
    void pasteImage();
    void exportImage();
    void toggleCompare(bool on);
    void enterAnnotationMode();
    void finishAnnotationMode();     // 退出标注：把未合并对象自动合并进图像（可撤销）
    void discardAnnotationMode();    // 换图/粘贴/撤销主图时丢弃标注会话
    void bakeAnnotation();           // 点「合并到图像」：提交并回到调整页
    bool isAnnotationMode() const { return m_annotationMode; }
    void runAiUpscale(int factor);
    Qt::Edges edgeAt(const QPoint &pos) const;

    CanvasWidget *m_canvas = nullptr;
    AnnotationView *m_annotView = nullptr;
    bool m_annotationMode = false;
    QWidget *m_emptyWidget = nullptr;
    QStackedLayout *m_stageStack = nullptr;
    InspectorPanel *m_inspector = nullptr;
    UndoController *m_undo = nullptr;
    QLabel *m_fileName = nullptr;
    QLabel *m_fileMeta = nullptr;
    QLabel *m_crumb = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_historyLabel = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QLabel *m_statusZoom = nullptr;
    QLabel *m_toast = nullptr;
    QTimer *m_toastTimer = nullptr;
    QToolButton *m_undoBtn = nullptr;
    QToolButton *m_redoBtn = nullptr;
    QToolButton *m_compareBtn = nullptr;
    QToolButton *m_checkerBtn = nullptr;
    QButtonGroup *m_railGroup = nullptr;
    QToolButton *m_railOpen = nullptr;
    QToolButton *m_railExport = nullptr;

    QImage m_original;
    QImage m_committed;
    QImage m_current;
    QImage m_editBase;       // 属性面板当前编辑会话的基准图，保证滑杆可逆、不层层叠加
    bool m_editSession = false;
    bool m_suppressUndoImageSignal = false;
    QString m_currentPath;
    QString m_pendingCommitLabel;
    int m_commitTaskId = 0;
    bool m_dirty = false;
    bool m_pendingFit = false;
    bool m_spaceCompare = false;
    bool m_resizing = false;
    bool m_titleDragging = false;
    QPoint m_dragPos;
};

#endif // UI_MAINWINDOW_H
