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
#include <QSize>
#include <QWidget>

class QSlider;
class QLabel;
class QButtonGroup;
class QComboBox;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QScrollArea;
class AnnotationPanel;
class AnnotationView;

class InspectorPanel : public QWidget
{
    Q_OBJECT
public:
    explicit InspectorPanel(QWidget *parent = nullptr);

    void setSourceImage(const QImage &image);
    void setDocumentSize(const QSize &size);
    void setEnabledEditing(bool enabled);
    void resetAll();
    FilterSpec currentSpec() const;
    int selectedTab() const;
    void setSelectedTab(int index);
    bool eventFilter(QObject *obj, QEvent *event) override;

    // 标注页：控件由 MainWindow 创建的 AnnotationView 驱动
    AnnotationPanel *annotationPanel() const { return m_annotPanel; }
    void setAnnotationView(AnnotationView *view);

    double cropAspectRatio() const { return m_cropRatio; }

signals:
    void previewRequested(const FilterSpec &spec);
    void commitRequested(const FilterSpec &spec, const QString &label);
    void resetOriginalRequested();
    void rotateRequested(int angle);
    void flipRequested(Qt::Orientation orientation);
    void cropDialogRequested(double aspectRatio, CropShape outputShape);
    void resizeRequested(const QSize &size, bool smooth);
    void aiUpscaleRequested(int factor);
    void localAdjustRequested();
    void repairRequested();
    void perspectiveRequested();
    void tabChanged(int index);

private:
    struct Param {
        QString name;
        QLabel *valueLabel = nullptr;
        QSlider *slider = nullptr;
        int defaultValue = 0;
        bool percent = false;
    };

    void buildAdjustTab();
    void buildFilterTab();
    void buildCropTab();
    void buildLocalTab();
    void buildAnnotationTab();
    void updateParamLabel(Param &param, int value);
    void refreshFilterThumbnails();
    void refreshFilterSelection();
    void applyCategoryFilter(int category);
    void updateResizeButton();
    void updateAiUpscaleUi();

    QTabWidget *m_tabs = nullptr;
    QButtonGroup *m_categoryGroup = nullptr;
    QButtonGroup *m_filterGroup = nullptr;
    QButtonGroup *m_ratioGroup = nullptr;
    QScrollArea *m_filterScroll = nullptr;
    QWidget *m_filterGridHost = nullptr;
    QLabel *m_filterCountLabel = nullptr;
    bool m_thumbsBuilt = false;
    QList<Param> m_params;
    QSlider *m_strengthSlider = nullptr;
    QLabel *m_strengthLabel = nullptr;
    QWidget *m_histogram = nullptr;
    QImage m_source;
    FilterKind m_filterKind = FilterKind::None;
    double m_cropRatio = 0.0;
    CropShape m_outputShape = CropShape::Rect;
    bool m_updating = false;

    // 裁剪标签内的「调整尺寸」内联控件
    QSpinBox *m_resizeW = nullptr;
    QSpinBox *m_resizeH = nullptr;
    QPushButton *m_lockAspect = nullptr;
    QComboBox *m_resizeInterp = nullptr;
    QPushButton *m_applyResize = nullptr;
    QLabel *m_resizeInfo = nullptr;

    // 裁剪标签内的「AI 超清放大」控件
    QComboBox *m_aiFactor = nullptr;
    QPushButton *m_aiUpscale = nullptr;
    QLabel *m_aiInfo = nullptr;
    QSize m_docSize;
    AnnotationPanel *m_annotPanel = nullptr;
    bool m_sizeUpdating = false;
};

#endif // UI_INSPECTORPANEL_H
