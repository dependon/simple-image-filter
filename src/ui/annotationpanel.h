/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 右侧「标注」页：工具网格、色板、粗细/橡皮大小、填充、文字选项、对象列表、清空/合并。
 * 纯受控视图：所有状态来自 AnnotationView，操作直接调用其槽。
 */
#ifndef UI_ANNOTATIONPANEL_H
#define UI_ANNOTATIONPANEL_H

#include "core/annotation.h"

#include <QColor>
#include <QHash>
#include <QVector>
#include <QWidget>

class AnnotationView;
class QButtonGroup;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QToolButton;

class AnnotationPanel : public QWidget
{
    Q_OBJECT
public:
    explicit AnnotationPanel(QWidget *parent = nullptr);

    void setView(AnnotationView *view);
    AnnotationView *view() const { return m_view; }
    void refresh();

signals:
    void bakeRequested();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void buildUi();
    void onToolClicked(int toolIndex);
    void onSwatchClicked(const QColor &color);
    void onCustomColor();
    void onWidthChanged(int value);
    void onSizeChanged(int value);
    void onFillClicked(Annotation::FillMode fill);
    void onClearClicked();
    QString colorNameFor(const QColor &color) const;

    AnnotationView *m_view = nullptr;
    bool m_refreshing = false;

    QButtonGroup *m_toolGroup = nullptr;
    QVector<QToolButton *> m_toolButtons;
    QVector<QToolButton *> m_swatches;
    QLabel *m_colorName = nullptr;

    QLabel *m_widthTitle = nullptr;
    QLabel *m_widthLabel = nullptr;
    QSlider *m_widthSlider = nullptr;

    QWidget *m_fillRow = nullptr;
    QButtonGroup *m_fillGroup = nullptr;

    QWidget *m_textRow = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QSlider *m_sizeSlider = nullptr;
    QPushButton *m_boldBtn = nullptr;
    QPushButton *m_plateBtn = nullptr;

    QListWidget *m_list = nullptr;
    QLabel *m_countLabel = nullptr;
    QPushButton *m_clearBtn = nullptr;
    QPushButton *m_bakeBtn = nullptr;
    QLabel *m_tip = nullptr;
    QHash<int, int> m_rowToId;   // 列表行号 -> 对象 id
};

#endif // UI_ANNOTATIONPANEL_H
