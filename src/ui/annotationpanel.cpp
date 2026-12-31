/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "annotationpanel.h"
#include "annotationview.h"
#include "theme.h"
#include "icons.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

struct SwatchDef {
    QRgb rgb;
    const char *name;
};

const QList<SwatchDef> &swatchDefs()
{
    static const QList<SwatchDef> defs = {
        {0xF2555A, "红色"}, {0xFF9F43, "橙色"}, {0xFFD43B, "黄色"}, {0x35C47C, "绿色"},
        {0x22C7C7, "青色"}, {0x4C8DF6, "蓝色"}, {0x9B6BF5, "紫色"}, {0xF05FCB, "品红"},
        {0xFFFFFF, "白色"}, {0x111318, "黑色"}
    };
    return defs;
}

QString toolIconName(Annotation::Tool tool)
{
    switch (tool) {
    case Annotation::Tool::Select:    return QStringLiteral("tool_select");
    case Annotation::Tool::Brush:     return QStringLiteral("tool_brush");
    case Annotation::Tool::Highlight: return QStringLiteral("tool_highlight");
    case Annotation::Tool::Eraser:    return QStringLiteral("tool_eraser");
    case Annotation::Tool::Line:      return QStringLiteral("tool_line");
    case Annotation::Tool::Arrow:     return QStringLiteral("tool_arrow");
    case Annotation::Tool::Rect:      return QStringLiteral("tool_rect");
    case Annotation::Tool::RoundRect: return QStringLiteral("tool_roundrect");
    case Annotation::Tool::Ellipse:   return QStringLiteral("tool_ellipse");
    case Annotation::Tool::Text:      return QStringLiteral("tool_text");
    }
    return QStringLiteral("tool_select");
}

QLabel *groupTitle(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #A6AEBC; background: transparent;"));
    return l;
}

} // namespace

AnnotationPanel::AnnotationPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("annotationPanel"));
    buildUi();
    refresh();
}

void AnnotationPanel::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("annScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("annContent"));
    content->setStyleSheet(QStringLiteral("QWidget#annContent { background: transparent; }"));
    auto *lay = new QVBoxLayout(content);
    lay->setContentsMargins(14, 12, 14, 8);
    lay->setSpacing(8);
    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    auto *title = new QLabel(QStringLiteral("标注与涂鸦"), this);
    title->setStyleSheet(QStringLiteral("font-size: 14px; font-weight: 600; color: #EEF0F4;"));
    lay->addWidget(title);

    auto *desc = new QLabel(QStringLiteral("在图片上直接绘制；切到「选择」后可点选对象、拖动、缩放或删除。"), this);
    desc->setWordWrap(true);
    desc->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #717A89; line-height: 1.55;"));
    lay->addWidget(desc);

    // ---------- 工具 ----------
    lay->addWidget(groupTitle(QStringLiteral("工具"), this));
    auto *toolGrid = new QWidget(this);
    toolGrid->setObjectName(QStringLiteral("annToolGrid"));
    auto *grid = new QGridLayout(toolGrid);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(5);
    grid->setVerticalSpacing(5);
    m_toolGroup = new QButtonGroup(this);
    m_toolGroup->setExclusive(true);
    const QList<Annotation::Tool> tools = Annotation::drawingTools();
    for (int i = 0; i < tools.size(); ++i) {
        const Annotation::Tool t = tools.at(i);
        auto *b = new QToolButton(toolGrid);
        b->setObjectName(QStringLiteral("annTool_%1").arg(static_cast<int>(t)));
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIcon(ui::icon(toolIconName(t), QColor(theme::Text2)));
        b->setIconSize(QSize(18, 18));
        b->setText(Annotation::toolName(t));
        b->setToolTip(Annotation::toolHint(t));
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedHeight(46);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { background: #272B33; color: #A6AEBC; border: 1px solid #2A2F38; border-radius: 8px;"
            " padding: 3px 1px; min-height: 0; font-size: 10px; }"
            "QToolButton:hover { background: #313640; color: #EEF0F4; }"
            "QToolButton:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"));
        m_toolGroup->addButton(b, static_cast<int>(t));
        m_toolButtons.append(b);
        grid->addWidget(b, i / 5, i % 5);
    }
    lay->addWidget(toolGrid);
    connect(m_toolGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked),
            this, [this](QAbstractButton *b) {
                if (m_refreshing) return;
                onToolClicked(m_toolGroup->id(b));
            });

    // ---------- 颜色 ----------
    auto *colorHead = new QHBoxLayout;
    colorHead->setContentsMargins(0, 0, 0, 0);
    colorHead->setSpacing(8);
    colorHead->addWidget(groupTitle(QStringLiteral("颜色"), this));
    colorHead->addStretch();
    m_colorName = new QLabel(QStringLiteral("红色"), this);
    m_colorName->setObjectName(QStringLiteral("annColorName"));
    m_colorName->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #717A89;"));
    colorHead->addWidget(m_colorName);
    auto *customBtn = new QToolButton(this);
    customBtn->setObjectName(QStringLiteral("annCustomColor"));
    customBtn->setText(QStringLiteral("自定义"));
    customBtn->setCursor(Qt::PointingHandCursor);
    customBtn->setFixedHeight(22);
    customBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #272B33; color: #A6AEBC; border: 1px solid #353B46; border-radius: 6px;"
        " padding: 0 7px; min-height: 0; font-size: 11px; }"
        "QToolButton:hover { background: #313640; color: #EEF0F4; }"));
    colorHead->addWidget(customBtn);
    lay->addLayout(colorHead);
    connect(customBtn, &QToolButton::clicked, this, &AnnotationPanel::onCustomColor);

    auto *swatchRow = new QHBoxLayout;
    swatchRow->setContentsMargins(0, 0, 0, 0);
    swatchRow->setSpacing(5);
    m_swatches.clear();
    for (const SwatchDef &def : swatchDefs()) {
        const QColor c(def.rgb);
        auto *b = new QToolButton(this);
        b->setObjectName(QStringLiteral("annSwatch_%1").arg(c.name().mid(1).toUpper()));
        b->setFixedSize(22, 22);
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(QString::fromUtf8(def.name));
        b->setProperty("annColor", c.name());
        b->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: 2px solid rgba(255,255,255,45); border-radius: 11px; padding: 0; min-height: 0; }"
            "QToolButton:hover { border: 2px solid #FFFFFF; }"
            "QToolButton:checked { border: 2px solid #4C8DF6; }").arg(c.name()));
        connect(b, &QToolButton::clicked, this, [this, c] { onSwatchClicked(c); });
        m_swatches.append(b);
        swatchRow->addWidget(b);
    }
    swatchRow->addStretch();
    lay->addLayout(swatchRow);

    // ---------- 粗细 / 橡皮大小 ----------
    auto *widthHead = new QHBoxLayout;
    widthHead->setContentsMargins(0, 2, 0, 0);
    m_widthTitle = groupTitle(QStringLiteral("粗细"), this);
    m_widthTitle->setObjectName(QStringLiteral("annWidthTitle"));
    widthHead->addWidget(m_widthTitle);
    widthHead->addStretch();
    m_widthLabel = new QLabel(QStringLiteral("4 px"), this);
    m_widthLabel->setObjectName(QStringLiteral("annWidthLabel"));
    m_widthLabel->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #EEF0F4;"));
    widthHead->addWidget(m_widthLabel);
    lay->addLayout(widthHead);

    m_widthSlider = new QSlider(Qt::Horizontal, this);
    m_widthSlider->setObjectName(QStringLiteral("annWidthSlider"));
    m_widthSlider->setRange(1, 20);
    m_widthSlider->setValue(4);
    lay->addWidget(m_widthSlider);
    connect(m_widthSlider, &QSlider::valueChanged, this, &AnnotationPanel::onWidthChanged);

    // ---------- 填充 ----------
    m_fillRow = new QWidget(this);
    auto *fillLay = new QVBoxLayout(m_fillRow);
    fillLay->setContentsMargins(0, 2, 0, 0);
    fillLay->setSpacing(6);
    fillLay->addWidget(groupTitle(QStringLiteral("填充"), m_fillRow));
    auto *fillBtns = new QHBoxLayout;
    fillBtns->setContentsMargins(0, 0, 0, 0);
    fillBtns->setSpacing(5);
    m_fillGroup = new QButtonGroup(this);
    m_fillGroup->setExclusive(true);
    struct FillDef { Annotation::FillMode mode; QString name; };
    const QList<FillDef> fills = {
        {Annotation::FillMode::None, QStringLiteral("仅描边")},
        {Annotation::FillMode::Solid, QStringLiteral("纯填充")},
        {Annotation::FillMode::Both, QStringLiteral("描边 + 填充")}
    };
    for (const FillDef &fd : fills) {
        auto *b = new QPushButton(fd.name, m_fillRow);
        b->setObjectName(QStringLiteral("annFill_%1").arg(static_cast<int>(fd.mode)));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setStyleSheet(QStringLiteral(
            "QPushButton { background: #181A1F; color: #A6AEBC; border: 1px solid #353B46; border-radius: 7px;"
            " padding: 4px 2px; min-height: 22px; font-size: 11.5px; }"
            "QPushButton:hover { color: #EEF0F4; }"
            "QPushButton:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; font-weight: 600; }"));
        m_fillGroup->addButton(b, static_cast<int>(fd.mode));
        fillBtns->addWidget(b);
    }
    fillLay->addLayout(fillBtns);
    lay->addWidget(m_fillRow);
    connect(m_fillGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked),
            this, [this](QAbstractButton *b) {
                if (m_refreshing) return;
                onFillClicked(static_cast<Annotation::FillMode>(m_fillGroup->id(b)));
            });

    // ---------- 文字选项 ----------
    m_textRow = new QWidget(this);
    auto *textLay = new QVBoxLayout(m_textRow);
    textLay->setContentsMargins(0, 2, 0, 0);
    textLay->setSpacing(6);
    auto *sizeHead = new QHBoxLayout;
    sizeHead->setContentsMargins(0, 0, 0, 0);
    sizeHead->addWidget(groupTitle(QStringLiteral("字号"), m_textRow));
    sizeHead->addStretch();
    m_sizeLabel = new QLabel(QStringLiteral("28 px"), m_textRow);
    m_sizeLabel->setObjectName(QStringLiteral("annSizeLabel"));
    m_sizeLabel->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #EEF0F4;"));
    sizeHead->addWidget(m_sizeLabel);
    textLay->addLayout(sizeHead);
    m_sizeSlider = new QSlider(Qt::Horizontal, m_textRow);
    m_sizeSlider->setObjectName(QStringLiteral("annSizeSlider"));
    m_sizeSlider->setRange(14, 72);
    m_sizeSlider->setValue(28);
    textLay->addWidget(m_sizeSlider);
    connect(m_sizeSlider, &QSlider::valueChanged, this, &AnnotationPanel::onSizeChanged);

    auto *textBtns = new QHBoxLayout;
    textBtns->setContentsMargins(0, 0, 0, 0);
    textBtns->setSpacing(5);
    const QString toggleStyle = QStringLiteral(
        "QPushButton { background: #272B33; color: #A6AEBC; border: 1px solid #2A2F38; border-radius: 7px;"
        " padding: 4px 6px; min-height: 22px; font-size: 11.5px; }"
        "QPushButton:hover { background: #313640; color: #EEF0F4; }"
        "QPushButton:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; font-weight: 600; }");
    m_boldBtn = new QPushButton(QStringLiteral("加粗"), m_textRow);
    m_boldBtn->setObjectName(QStringLiteral("annBold"));
    m_boldBtn->setCheckable(true);
    m_boldBtn->setCursor(Qt::PointingHandCursor);
    m_boldBtn->setStyleSheet(toggleStyle);
    m_plateBtn = new QPushButton(QStringLiteral("文字底片"), m_textRow);
    m_plateBtn->setObjectName(QStringLiteral("annPlate"));
    m_plateBtn->setCheckable(true);
    m_plateBtn->setCursor(Qt::PointingHandCursor);
    m_plateBtn->setStyleSheet(toggleStyle);
    textBtns->addWidget(m_boldBtn);
    textBtns->addWidget(m_plateBtn);
    textLay->addLayout(textBtns);
    lay->addWidget(m_textRow);
    connect(m_boldBtn, &QPushButton::clicked, this, [this] {
        if (!m_refreshing && m_view) m_view->setTextBold(m_boldBtn->isChecked());
    });
    connect(m_plateBtn, &QPushButton::clicked, this, [this] {
        if (!m_refreshing && m_view) m_view->setTextPlate(m_plateBtn->isChecked());
    });

    // ---------- 对象列表 ----------
    auto *objHead = new QHBoxLayout;
    objHead->setContentsMargins(0, 2, 0, 0);
    objHead->setSpacing(6);
    auto *objTitle = groupTitle(QStringLiteral("标注对象"), this);
    objHead->addWidget(objTitle);
    m_countLabel = new QLabel(QStringLiteral("0"), this);
    m_countLabel->setObjectName(QStringLiteral("annCount"));
    m_countLabel->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #717A89;"));
    objHead->addWidget(m_countLabel);
    objHead->addStretch();
    m_clearBtn = new QPushButton(QStringLiteral("清空全部"), this);
    m_clearBtn->setObjectName(QStringLiteral("annClear"));
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    m_clearBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; border: none; color: #717A89; font-size: 11.5px;"
        " padding: 2px 4px; min-height: 0; }"
        "QPushButton:hover { color: #EE6464; }"
        "QPushButton:disabled { color: #454C58; }"));
    objHead->addWidget(m_clearBtn);
    lay->addLayout(objHead);
    connect(m_clearBtn, &QPushButton::clicked, this, &AnnotationPanel::onClearClicked);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("annObjectList"));
    m_list->setFixedHeight(68);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background: #131519; border: 1px solid #2A2F38; border-radius: 8px; padding: 3px; outline: 0; }"
        "QListWidget::item { border-radius: 6px; margin: 0; padding: 0; }"
        "QListWidget::item:hover { background: #313640; }"
        "QListWidget::item:selected { background: #2A3D5C; }"));
    lay->addWidget(m_list, 1);

    // ---------- 提示与合并 ----------
    m_tip = new QLabel(this);
    m_tip->setObjectName(QStringLiteral("annTip"));
    m_tip->setWordWrap(true);
    m_tip->setStyleSheet(QStringLiteral("font-size: 11px; color: #717A89; line-height: 1.5;"));
    lay->addWidget(m_tip);

    m_bakeBtn = new QPushButton(QStringLiteral("合并到图像"), this);
    m_bakeBtn->setObjectName(QStringLiteral("annBakeButton"));
    m_bakeBtn->setProperty("primary", true);
    m_bakeBtn->setCursor(Qt::PointingHandCursor);
    m_bakeBtn->setMinimumHeight(34);
    connect(m_bakeBtn, &QPushButton::clicked, this, [this] {
        if (m_refreshing || !m_view) return;
        emit bakeRequested();
    });

    auto *footNote = new QLabel(QStringLiteral("合并后烧录进画面，可随时撤销；未合并前标注保持可编辑"), this);
    footNote->setWordWrap(true);
    footNote->setAlignment(Qt::AlignCenter);
    footNote->setStyleSheet(QStringLiteral("font-size: 10.5px; color: #717A89; background: transparent;"));

    // 底部固定区：合并按钮不随内容滚动
    auto *foot = new QWidget(this);
    auto *footLay = new QVBoxLayout(foot);
    footLay->setContentsMargins(14, 8, 14, 10);
    footLay->setSpacing(6);
    footLay->addWidget(m_bakeBtn);
    footLay->addWidget(footNote);
    root->addWidget(foot);
}

void AnnotationPanel::setView(AnnotationView *view)
{
    if (m_view) {
        disconnect(m_view, nullptr, this, nullptr);
    }
    m_view = view;
    if (m_view) {
        connect(m_view, &AnnotationView::stateChanged, this, &AnnotationPanel::refresh);
    }
    refresh();
}

QString AnnotationPanel::colorNameFor(const QColor &color) const
{
    for (const SwatchDef &def : swatchDefs()) {
        if (QColor(def.rgb).rgb() == color.rgb())
            return QString::fromUtf8(def.name);
    }
    return QStringLiteral("自定义");
}

void AnnotationPanel::refresh()
{
    m_refreshing = true;

    const bool usable = m_view && m_view->hasImage();
    setEnabled(usable);
    if (!usable) {
        m_rowToId.clear();
        m_list->clear();
        m_countLabel->setText(QStringLiteral("0"));
        m_clearBtn->setEnabled(false);
        m_bakeBtn->setEnabled(false);
        m_tip->setText(m_view ? QStringLiteral("请先打开图片") : QStringLiteral("标注功能待图片载入后可用"));
        m_refreshing = false;
        return;
    }

    const Annotation::Tool tool = m_view->tool();
    const Annotation::Object *sel = m_view->selectedObject();

    // 工具
    if (QAbstractButton *b = m_toolGroup->button(static_cast<int>(tool)))
        b->setChecked(true);

    // 颜色
    const QColor curColor = m_view->currentColor();
    for (QToolButton *b : m_swatches) {
        const QColor c(b->property("annColor").toString());
        b->setChecked(c.rgb() == curColor.rgb());
    }
    m_colorName->setText(colorNameFor(curColor));

    // 粗细 / 橡皮大小
    const bool eraser = tool == Annotation::Tool::Eraser;
    if (eraser) {
        m_widthTitle->setText(QStringLiteral("橡皮大小"));
        m_widthSlider->setRange(12, 80);
        const int v = m_view->eraserSize();
        if (m_widthSlider->value() != v) m_widthSlider->setValue(v);
        m_widthLabel->setText(QStringLiteral("%1 px").arg(v));
    } else {
        m_widthTitle->setText(QStringLiteral("粗细"));
        m_widthSlider->setRange(1, 20);
        const int v = m_view->displayWidth();
        if (m_widthSlider->value() != v) m_widthSlider->setValue(v);
        m_widthLabel->setText(QStringLiteral("%1 px").arg(v));
    }

    // 填充
    const bool shapeCtx = sel ? Annotation::isShape(sel->tool) : Annotation::isShape(tool);
    m_fillRow->setVisible(shapeCtx);
    if (shapeCtx) {
        const int fillId = static_cast<int>(m_view->currentFill());
        if (QAbstractButton *b = m_fillGroup->button(fillId))
            b->setChecked(true);
    }

    // 文字
    const bool textCtx = sel ? (sel->tool == Annotation::Tool::Text)
                             : (tool == Annotation::Tool::Text);
    m_textRow->setVisible(textCtx);
    if (textCtx) {
        const int sv = m_view->displayTextSize();
        m_sizeSlider->setRange(14, 72);
        if (m_sizeSlider->value() != sv) m_sizeSlider->setValue(sv);
        m_sizeLabel->setText(QStringLiteral("%1 px").arg(sv));
        m_boldBtn->setChecked(m_view->textBold());
        m_plateBtn->setChecked(m_view->textPlate());
    }

    // 对象列表（倒序：列表顶部为最上层）
    m_rowToId.clear();
    m_list->clear();
    const Annotation::Scene &objs = m_view->objects();
    m_countLabel->setText(QString::number(objs.size()));
    m_clearBtn->setEnabled(!objs.isEmpty());
    m_bakeBtn->setEnabled(!objs.isEmpty());

    if (objs.isEmpty()) {
        auto *item = new QListWidgetItem();
        item->setFlags(Qt::NoItemFlags);
        item->setSizeHint(QSize(0, 50));
        m_list->addItem(item);
        auto *ph = new QLabel(QStringLiteral("还没有标注对象\n选好工具后在图片上绘制"), m_list);
        ph->setAlignment(Qt::AlignCenter);
        ph->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        ph->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px; background: transparent;"));
        m_list->setItemWidget(item, ph);
    } else {
        int selectedRow = -1;
        for (int i = objs.size() - 1; i >= 0; --i) {
            const Annotation::Object &obj = objs.at(i);
            QString sum;
            if (obj.tool == Annotation::Tool::Text) {
                sum = obj.text.simplified();
                if (sum.size() > 10)
                    sum = sum.left(10) + QStringLiteral("…");
            }
            auto *item = new QListWidgetItem();
            item->setData(Qt::UserRole, obj.id);
            item->setSizeHint(QSize(0, 30));
            m_list->addItem(item);

            auto *row = new QWidget(m_list);
            row->setProperty("annRowId", obj.id);
            row->setAttribute(Qt::WA_TranslucentBackground, true);
            row->installEventFilter(this);
            auto *rl = new QHBoxLayout(row);
            rl->setContentsMargins(6, 0, 2, 0);
            rl->setSpacing(6);

            auto *dot = new QLabel(row);
            dot->setFixedSize(10, 10);
            dot->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            dot->setStyleSheet(QStringLiteral(
                "background: %1; border-radius: 5px; border: 1px solid rgba(255,255,255,40);").arg(obj.color.name()));
            auto *name = new QLabel(Annotation::toolName(obj.tool), row);
            name->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            name->setStyleSheet(QStringLiteral("font-size: 11.5px; color: #EEF0F4; background: transparent;"));
            auto *sumLabel = new QLabel(sum, row);
            sumLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            sumLabel->setStyleSheet(QStringLiteral("font-size: 11px; color: #717A89; background: transparent;"));
            sumLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            auto *del = new QToolButton(row);
            del->setObjectName(QStringLiteral("annRowDel_%1").arg(obj.id));
            del->setText(QStringLiteral("×"));
            del->setFixedSize(22, 22);
            del->setCursor(Qt::PointingHandCursor);
            del->setToolTip(QStringLiteral("删除此对象"));
            del->setStyleSheet(QStringLiteral(
                "QToolButton { background: transparent; border: none; color: #717A89; font-size: 15px;"
                " padding: 0; min-height: 0; }"
                "QToolButton:hover { color: #EE6464; background: rgba(238,100,100,0.15); border-radius: 5px; }"));
            connect(del, &QToolButton::clicked, this, [this, id = obj.id] {
                if (m_view) m_view->deleteObject(id);
            });

            rl->addWidget(dot);
            rl->addWidget(name);
            rl->addWidget(sumLabel, 1);
            rl->addWidget(del);
            m_list->setItemWidget(item, row);

            const int rowIdx = m_list->row(item);
            m_rowToId.insert(rowIdx, obj.id);
            if (obj.id == m_view->selectedId())
                selectedRow = rowIdx;
        }
        if (selectedRow >= 0)
            m_list->setCurrentRow(selectedRow);
        else
            m_list->clearSelection();
    }

    m_tip->setText(Annotation::toolHint(tool));
    // 列表高度随对象数量自适应（最多 150，内部滚动），避免在滚动页里被压扁
    if (objs.isEmpty())
        m_list->setFixedHeight(68);
    else
        m_list->setFixedHeight(std::max(76, std::min(150, 30 * static_cast<int>(objs.size()) + 12)));
    m_refreshing = false;
}

void AnnotationPanel::onToolClicked(int toolIndex)
{
    if (!m_view) return;
    m_view->setTool(static_cast<Annotation::Tool>(toolIndex));
}

void AnnotationPanel::onSwatchClicked(const QColor &color)
{
    if (!m_view) return;
    m_view->setColor(color);
}

void AnnotationPanel::onCustomColor()
{
    if (!m_view) return;
    const QColor c = QColorDialog::getColor(m_view->currentColor(), this,
                                            QStringLiteral("选择标注颜色"));
    if (c.isValid())
        m_view->setColor(c);
}

void AnnotationPanel::onWidthChanged(int value)
{
    if (m_refreshing || !m_view) return;
    if (m_view->tool() == Annotation::Tool::Eraser)
        m_view->setEraserSize(value);
    else
        m_view->setWidth(value);
}

void AnnotationPanel::onSizeChanged(int value)
{
    if (m_refreshing || !m_view) return;
    m_view->setTextSize(value);
}

void AnnotationPanel::onFillClicked(Annotation::FillMode fill)
{
    if (!m_view) return;
    m_view->setFill(fill);
}

void AnnotationPanel::onClearClicked()
{
    if (!m_view) return;
    m_view->clearObjects();
}

bool AnnotationPanel::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        const QVariant v = obj->property("annRowId");
        if (v.isValid() && m_view) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_view->selectObject(v.toInt());
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}
