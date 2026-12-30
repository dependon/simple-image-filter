/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 右侧属性面板：调整 / 滤镜 / 裁剪 三标签，替代旧版悬浮栏与右键多级菜单。
 */
#ifndef UI_INSPECTORPANEL_H
#define UI_INSPECTORPANEL_H

#include "core/filterpipeline.h"
#include "core/cropgeometry.h"

#include <QImage>
#include <QWidget>

class QSlider;
class QLabel;
class QButtonGroup;
class QTabWidget;

class InspectorPanel : public QWidget
{
    Q_OBJECT
public:
    explicit InspectorPanel(QWidget *parent = nullptr);

    void setSourceImage(const QImage &image);
    void setEnabledEditing(bool enabled);
    void resetAll();
    FilterSpec currentSpec() const;
    int selectedTab() const;
    void setSelectedTab(int index);
    bool eventFilter(QObject *obj, QEvent *event) override;

    double cropAspectRatio() const { return m_cropRatio; }

signals:
    void previewRequested(const FilterSpec &spec);
    void commitRequested(const FilterSpec &spec, const QString &label);
    void resetOriginalRequested();
    void rotateRequested(int angle);
    void flipRequested(Qt::Orientation orientation);
    void cropDialogRequested(double aspectRatio, CropShape outputShape);
    void resizeDialogRequested();
    void tabChanged(int index);

private:
    struct Param {
        QLabel *valueLabel = nullptr;
        QSlider *slider = nullptr;
        int defaultValue = 0;
        bool percent = false;
    };

    void buildAdjustTab();
    void buildFilterTab();
    void buildCropTab();
    void updateParamLabel(Param &param, int value);
    void refreshFilterThumbnails();

    QTabWidget *m_tabs = nullptr;
    QButtonGroup *m_categoryGroup = nullptr;
    QButtonGroup *m_filterGroup = nullptr;
    QButtonGroup *m_ratioGroup = nullptr;
    QList<Param> m_params;
    QSlider *m_strengthSlider = nullptr;
    QLabel *m_strengthLabel = nullptr;
    QWidget *m_histogram = nullptr;
    QImage m_source;
    FilterKind m_filterKind = FilterKind::None;
    double m_cropRatio = 0.0;
    CropShape m_outputShape = CropShape::Rect;
    bool m_updating = false;
};

#endif // UI_INSPECTORPANEL_H
