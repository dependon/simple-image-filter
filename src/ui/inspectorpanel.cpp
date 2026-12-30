/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "inspectorpanel.h"
#include "theme.h"
#include "icons.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QPushButton *chipButton(const QString &text, QWidget *parent, bool checkable = false)
{
    auto *b = new QPushButton(text, parent);
    b->setCheckable(checkable);
    b->setObjectName(QStringLiteral("chip"));
    b->setStyleSheet(QStringLiteral(
        "QPushButton#chip { background: #272B33; color: #A6AEBC; border: 1px solid #353B46;"
        "border-radius: 14px; padding: 4px 11px; min-height: 24px; font-size: 11px; }"
        "QPushButton#chip:hover { background: #313640; color: #EEF0F4; }"
        "QPushButton#chip:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"));
    return b;
}

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: 600; color: #A6AEBC;"));
    return label;
}

QPushButton *primaryButton(const QString &text, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setProperty("primary", true);
    return b;
}

class HistogramWidget : public QWidget
{
public:
    explicit HistogramWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(64); }

    void setImage(const QImage &image)
    {
        m_bins.fill(0);
        if (!image.isNull()) {
            const QImage small = image.convertToFormat(QImage::Format_RGB32)
                                     .scaled(160, 120, Qt::IgnoreAspectRatio, Qt::FastTransformation);
            for (int y = 0; y < small.height(); y += 2) {
                const QRgb *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
                for (int x = 0; x < small.width(); x += 2)
                    ++m_bins[qGray(line[x]) * 64 / 256];
            }
        }
        m_max = 1;
        for (int v : m_bins) m_max = std::max(m_max, v);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(theme::BgCanvas));
        p.setPen(QColor(theme::BorderSoft));
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
        const int n = 64;
        const double bw = static_cast<double>(width() - 16) / n;
        for (int i = 0; i < n; ++i) {
            const double h = static_cast<double>(m_bins[i]) / m_max * (height() - 16);
            p.fillRect(QRectF(8 + i * bw, height() - 8 - h, std::max(1.0, bw - 1.0), h),
                       QColor(76, 141, 246, 190));
        }
    }

private:
    QVector<int> m_bins = QVector<int>(64, 0);
    int m_max = 1;
};

} // namespace

InspectorPanel::InspectorPanel(QWidget *parent)
    : QWidget(parent)
{
    setFixedWidth(320);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_tabs = new QTabWidget(this);
    root->addWidget(m_tabs);
    buildAdjustTab();
    buildFilterTab();
    buildCropTab();
    connect(m_tabs, &QTabWidget::currentChanged, this, &InspectorPanel::tabChanged);
}

void InspectorPanel::buildAdjustTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(14);
    scroll->setWidget(page);
    m_tabs->addTab(scroll, QStringLiteral("调整"));

    auto *histHead = new QHBoxLayout;
    histHead->addWidget(sectionLabel(QStringLiteral("原图直方图"), page));
    auto *autoBtn = new QPushButton(QStringLiteral("恢复默认"), page);
    autoBtn->setObjectName(QStringLiteral("link"));
    autoBtn->setFlat(true);
    autoBtn->setStyleSheet(QStringLiteral("QPushButton { color: #4C8DF6; border: 0; font-size: 11px; min-height: 20px; }"));
    histHead->addStretch();
    histHead->addWidget(autoBtn);
    lay->addLayout(histHead);

    m_histogram = new HistogramWidget(page);
    lay->addWidget(m_histogram);
    lay->addWidget(sectionLabel(QStringLiteral("基础参数"), page));

    const QStringList names = {
        QStringLiteral("亮度"), QStringLiteral("对比度"), QStringLiteral("饱和度"),
        QStringLiteral("色温"), QStringLiteral("透明度")
    };
    for (int i = 0; i < names.size(); ++i) {
        Param p;
        p.percent = (i == 4);
        p.defaultValue = p.percent ? 100 : 0;
        auto *row = new QVBoxLayout;
        row->setSpacing(5);
        auto *head = new QHBoxLayout;
        auto *nameLabel = new QLabel(names[i], page);
        nameLabel->setStyleSheet(QStringLiteral("color: #EEF0F4; font-size: 12px;"));
        p.valueLabel = new QLabel(page);
        p.valueLabel->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px; background: #272B33;"
                                                  "border: 1px solid #2A2F38; border-radius: 4px; padding: 1px 8px;"));
        p.slider = new QSlider(Qt::Horizontal, page);
        p.slider->setObjectName(QStringLiteral("paramSlider%1").arg(i));
        p.slider->setRange(p.percent ? 0 : -100, 100);
        p.slider->setValue(p.defaultValue);
        p.slider->setToolTip(QStringLiteral("双击滑块复位；拖动实时预览"));
        p.slider->installEventFilter(this);
        head->addWidget(nameLabel);
        head->addStretch();
        head->addWidget(p.valueLabel);
        row->addLayout(head);
        row->addWidget(p.slider);
        lay->addLayout(row);
        updateParamLabel(p, p.defaultValue);
        m_params.append(p);

        const QString paramName = names[i];
        connect(p.slider, &QSlider::valueChanged, this, [this, i, paramName](int v) {
            if (m_updating) return;
            updateParamLabel(m_params[i], v);
            emit previewRequested(currentSpec());
        });
        connect(p.slider, &QSlider::sliderReleased, this, [this, paramName] {
            emit commitRequested(currentSpec(), paramName);
        });
    }

    connect(autoBtn, &QPushButton::clicked, this, [this] {
        m_updating = true;
        for (Param &p : m_params) p.slider->setValue(p.defaultValue);
        m_updating = false;
        emit previewRequested(currentSpec());
        emit commitRequested(currentSpec(), QStringLiteral("恢复默认参数"));
    });

    lay->addSpacing(4);
    lay->addWidget(sectionLabel(QStringLiteral("快速旋转与翻转"), page));
    auto *quick = new QHBoxLayout;
    quick->setSpacing(6);
    struct QuickBtn { QString icon; QString tip; };
    const QList<QuickBtn> quickBtns = {
        {QStringLiteral("rotate_l"), QStringLiteral("左转 90°")},
        {QStringLiteral("rotate_r"), QStringLiteral("右转 90°")},
        {QStringLiteral("flip_h"), QStringLiteral("水平翻转")},
        {QStringLiteral("flip_v"), QStringLiteral("垂直翻转")}
    };
    for (const auto &qb : quickBtns) {
        auto *b = new QPushButton(ui::icon(qb.icon), QString(), page);
        b->setToolTip(qb.tip);
        b->setFixedSize(40, 32);
        if (qb.icon == QLatin1String("rotate_l"))
            connect(b, &QPushButton::clicked, this, [this] { emit rotateRequested(-90); });
        else if (qb.icon == QLatin1String("rotate_r"))
            connect(b, &QPushButton::clicked, this, [this] { emit rotateRequested(90); });
        else if (qb.icon == QLatin1String("flip_h"))
            connect(b, &QPushButton::clicked, this, [this] { emit flipRequested(Qt::Horizontal); });
        else
            connect(b, &QPushButton::clicked, this, [this] { emit flipRequested(Qt::Vertical); });
        quick->addWidget(b);
    }
    quick->addStretch();
    lay->addLayout(quick);
    lay->addStretch();
}

void InspectorPanel::buildFilterTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(12);
    scroll->setWidget(page);
    m_tabs->addTab(scroll, QStringLiteral("滤镜"));

    lay->addWidget(sectionLabel(QStringLiteral("分类"), page));
    auto *catRow = new QHBoxLayout;
    catRow->setSpacing(6);
    m_categoryGroup = new QButtonGroup(this);
    const QStringList cats = {QStringLiteral("全部"), QStringLiteral("风格"), QStringLiteral("人像"), QStringLiteral("特效")};
    for (int i = 0; i < cats.size(); ++i) {
        auto *b = chipButton(cats[i], page, true);
        b->setProperty("category", i);
        if (i == 0) b->setChecked(true);
        m_categoryGroup->addButton(b, i);
        catRow->addWidget(b);
    }
    catRow->addStretch();
    lay->addLayout(catRow);

    lay->addWidget(sectionLabel(QStringLiteral("滤镜预设"), page));
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    m_filterGroup = new QButtonGroup(this);

    struct Preset { FilterKind kind; int category; };
    const QList<Preset> presets = {
        {FilterKind::None,      0}, {FilterKind::Warm,     1},
        {FilterKind::Cool,      1}, {FilterKind::OldPhoto, 1},
        {FilterKind::Gray,      1}, {FilterKind::Bilateral,2},
        {FilterKind::Metal,     3}, {FilterKind::Inverse,  3},
        {FilterKind::Contour,   3}, {FilterKind::Binary,   3},
        {FilterKind::Laplace,   3}, {FilterKind::Sobel,    3}
    };
    for (int i = 0; i < presets.size(); ++i) {
        auto *card = new QPushButton(page);
        card->setCheckable(true);
        card->setObjectName(QStringLiteral("filterCard"));
        card->setProperty("filterKind", static_cast<int>(presets[i].kind));
        card->setProperty("category", presets[i].category);
        card->setFixedSize(84, 94);
        card->setStyleSheet(QStringLiteral(
            "QPushButton#filterCard { background: #272B33; color: #A6AEBC; border: 1px solid #2A2F38;"
            "border-radius: 6px; font-size: 11px; padding: 0; }"
            "QPushButton#filterCard:hover { border-color: #4C8DF6; }"
            "QPushButton#filterCard:checked { border: 1px solid #4C8DF6; color: #9DC0FF; font-weight: 600; }"));
        auto *cardLay = new QVBoxLayout(card);
        cardLay->setContentsMargins(4, 4, 4, 4);
        cardLay->setSpacing(3);
        auto *thumb = new QLabel(card);
        thumb->setObjectName(QStringLiteral("thumb"));
        thumb->setFixedSize(74, 52);
        thumb->setAlignment(Qt::AlignCenter);
        auto *nm = new QLabel(FilterPipeline::filterName(presets[i].kind), card);
        nm->setAlignment(Qt::AlignCenter);
        nm->setStyleSheet(QStringLiteral("font-size: 11px; color: #C8CFDA;"));
        cardLay->addWidget(thumb);
        cardLay->addWidget(nm);
        m_filterGroup->addButton(card, static_cast<int>(presets[i].kind));
        grid->addWidget(card, i / 3, i % 3);
        if (presets[i].kind == FilterKind::None)
            card->setChecked(true);

        connect(card, &QPushButton::clicked, this, [this, kind = presets[i].kind] {
            m_filterKind = kind;
            emit previewRequested(currentSpec());
        });
    }
    lay->addLayout(grid);

    auto *strHead = new QHBoxLayout;
    strHead->addWidget(sectionLabel(QStringLiteral("滤镜强度"), page));
    m_strengthLabel = new QLabel(QStringLiteral("100%"), page);
    m_strengthLabel->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
    strHead->addStretch();
    strHead->addWidget(m_strengthLabel);
    lay->addLayout(strHead);
    m_strengthSlider = new QSlider(Qt::Horizontal, page);
    m_strengthSlider->setObjectName(QStringLiteral("strengthSlider"));
    m_strengthSlider->setRange(0, 100);
    m_strengthSlider->setValue(100);
    lay->addWidget(m_strengthSlider);
    connect(m_strengthSlider, &QSlider::valueChanged, this, [this](int v) {
        m_strengthLabel->setText(QStringLiteral("%1%").arg(v));
        if (!m_updating) emit previewRequested(currentSpec());
    });
    connect(m_strengthSlider, &QSlider::sliderReleased, this, [this] {
        emit commitRequested(currentSpec(),
                             QStringLiteral("应用滤镜 · %1").arg(FilterPipeline::filterName(m_filterKind)));
    });
    connect(m_categoryGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this,
            [this, grid](QAbstractButton *btn) {
        const int cat = m_categoryGroup->id(btn);
        for (int i = 0; i < grid->count(); ++i) {
            auto *w = grid->itemAt(i)->widget();
            if (w) w->setVisible(cat == 0 || w->property("category").toInt() == cat);
        }
    });

    auto *foot = new QHBoxLayout;
    foot->setSpacing(8);
    auto *resetBtn = new QPushButton(QStringLiteral("恢复原图"), page);
    auto *applyBtn = primaryButton(QStringLiteral("应用滤镜"), page);
    foot->addWidget(resetBtn);
    foot->addWidget(applyBtn);
    lay->addLayout(foot);
    lay->addStretch();
    connect(resetBtn, &QPushButton::clicked, this, &InspectorPanel::resetOriginalRequested);
    connect(applyBtn, &QPushButton::clicked, this, [this] {
        emit commitRequested(currentSpec(),
                             m_filterKind == FilterKind::None ? QStringLiteral("应用调整")
                                                              : FilterPipeline::filterName(m_filterKind));
    });
}

void InspectorPanel::buildCropTab()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(12);
    m_tabs->addTab(page, QStringLiteral("裁剪"));

    lay->addWidget(sectionLabel(QStringLiteral("裁剪比例"), page));
    auto *ratioRow = new QHBoxLayout;
    ratioRow->setSpacing(6);
    m_ratioGroup = new QButtonGroup(this);
    struct Ratio { QString name; double value; };
    const QList<Ratio> ratios = {
        {QStringLiteral("自由"), 0.0}, {QStringLiteral("1:1"), 1.0},
        {QStringLiteral("4:3"), 4.0 / 3.0}, {QStringLiteral("16:9"), 16.0 / 9.0},
        {QStringLiteral("3:4"), 0.75}
    };
    for (int i = 0; i < ratios.size(); ++i) {
        auto *b = chipButton(ratios[i].name, page, true);
        if (i == 0) b->setChecked(true);
        m_ratioGroup->addButton(b, i);
        ratioRow->addWidget(b);
    }
    ratioRow->addStretch();
    lay->addLayout(ratioRow);

    auto *shapeRow = new QHBoxLayout;
    shapeRow->addWidget(sectionLabel(QStringLiteral("输出形状"), page));
    auto *shapeCombo = new QComboBox(page);
    shapeCombo->addItem(QStringLiteral("矩形"), static_cast<int>(CropShape::Rect));
    shapeCombo->addItem(QStringLiteral("椭圆 / 圆"), static_cast<int>(CropShape::Ellipse));
    shapeRow->addWidget(shapeCombo);
    lay->addLayout(shapeRow);
    connect(shapeCombo, QOverload<int>::of(&QComboBox::activated), this, [this, shapeCombo](int) {
        m_outputShape = static_cast<CropShape>(shapeCombo->currentData().toInt());
    });

    lay->addSpacing(6);
    auto *cropBtn = primaryButton(QStringLiteral("裁剪画面（框选保留区域）"), page);
    auto *resizeBtn = new QPushButton(QStringLiteral("调整尺寸（修改宽高像素）"), page);
    lay->addWidget(cropBtn);
    lay->addWidget(resizeBtn);
    auto *hint = new QLabel(QStringLiteral("「裁剪画面」改变构图范围；「调整尺寸」按比例缩放像素分辨率，两者互不混淆。"), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px; line-height: 1.7;"));
    lay->addWidget(hint);
    lay->addStretch();

    connect(cropBtn, &QPushButton::clicked, this, [this] {
        emit cropDialogRequested(m_cropRatio, m_outputShape);
    });
    connect(resizeBtn, &QPushButton::clicked, this, &InspectorPanel::resizeDialogRequested);
    connect(m_ratioGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, [this](QAbstractButton *btn) {
        const int id = m_ratioGroup->id(btn);
        static const double vals[] = {0.0, 1.0, 4.0 / 3.0, 16.0 / 9.0, 0.75};
        if (id >= 0 && id < 5) m_cropRatio = vals[id];
    });
}

void InspectorPanel::updateParamLabel(Param &param, int value)
{
    param.valueLabel->setText(param.percent
        ? QStringLiteral("%1%").arg(value)
        : (value > 0 ? QStringLiteral("+%1").arg(value) : QString::number(value)));
}

FilterSpec InspectorPanel::currentSpec() const
{
    FilterSpec s;
    s.brightness  = m_params.size() > 0 ? m_params[0].slider->value() : 0;
    s.contrast    = m_params.size() > 1 ? m_params[1].slider->value() : 0;
    s.saturation  = m_params.size() > 2 ? m_params[2].slider->value() : 0;
    s.temperature = m_params.size() > 3 ? m_params[3].slider->value() : 0;
    s.opacity     = m_params.size() > 4 ? m_params[4].slider->value() : 100;
    s.kind = m_filterKind;
    s.strength = m_strengthSlider ? m_strengthSlider->value() : 100;
    return s;
}

void InspectorPanel::setSourceImage(const QImage &image)
{
    m_source = image;
    if (m_histogram) static_cast<HistogramWidget *>(m_histogram)->setImage(image);
    refreshFilterThumbnails();
}

void InspectorPanel::refreshFilterThumbnails()
{
    if (!m_tabs) return;
    const QImage thumbSource = m_source.isNull() ? QImage()
        : m_source.scaled(72, 50, Qt::KeepAspectRatio, Qt::FastTransformation);
    const QList<QPushButton *> cards = m_tabs->findChildren<QPushButton *>(QStringLiteral("filterCard"));
    for (QPushButton *card : cards) {
        auto *label = card->findChild<QLabel *>(QStringLiteral("thumb"));
        if (!label) continue;
        if (thumbSource.isNull()) {
            label->setPixmap(QPixmap());
            continue;
        }
        const auto kind = static_cast<FilterKind>(card->property("filterKind").toInt());
        FilterSpec spec;
        spec.kind = kind;
        spec.strength = 100;
        const QImage result = FilterPipeline::applySync(thumbSource, spec);
        label->setPixmap(QPixmap::fromImage(result).scaled(72, 50, Qt::KeepAspectRatio,
                                                          Qt::SmoothTransformation));
    }
}

void InspectorPanel::setEnabledEditing(bool enabled)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        m_tabs->setTabEnabled(i, enabled);
        if (auto *page = m_tabs->widget(i))
            page->setEnabled(enabled);
    }
}

void InspectorPanel::resetAll()
{
    m_updating = true;
    for (Param &p : m_params) {
        p.slider->setValue(p.defaultValue);
        updateParamLabel(p, p.defaultValue);
    }
    if (m_strengthSlider) m_strengthSlider->setValue(100);
    m_filterKind = FilterKind::None;
    if (m_filterGroup) {
        for (QAbstractButton *b : m_filterGroup->buttons())
            b->setChecked(b->group()->id(b) == static_cast<int>(FilterKind::None));
    }
    m_updating = false;
}

int InspectorPanel::selectedTab() const { return m_tabs ? m_tabs->currentIndex() : 0; }
void InspectorPanel::setSelectedTab(int index) { if (m_tabs) m_tabs->setCurrentIndex(index); }

bool InspectorPanel::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonDblClick) {
        for (int i = 0; i < m_params.size(); ++i) {
            if (m_params[i].slider == obj) {
                m_params[i].slider->setValue(m_params[i].defaultValue);
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}
