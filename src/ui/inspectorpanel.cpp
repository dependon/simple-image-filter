/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "inspectorpanel.h"
#include "core/superres.h"
#include "annotationpanel.h"
#include "theme.h"
#include "icons.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QPushButton *chipButton(const QString &text, QWidget *parent, bool checkable = false)
{
    auto *b = new QPushButton(text, parent);
    b->setCheckable(checkable);
    b->setProperty("chip", true);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QStringLiteral(
        "QPushButton[chip='true'] { background: #272B33; color: #A6AEBC; border: 1px solid #353B46;"
        "border-radius: 14px; padding: 4px 11px; min-height: 24px; font-size: 11px; }"
        "QPushButton[chip='true']:hover { background: #313640; color: #EEF0F4; }"
        "QPushButton[chip='true']:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"));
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
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

// 滤镜缩略图统一使用的示例风光图：不依赖用户打开的图片，保证预设网格始终清晰好看。
QImage makePresetScene()
{
    QImage img(320, 216, QImage::Format_ARGB32);
    img.fill(QColor(QStringLiteral("#1E3557")));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    QLinearGradient sky(0, 0, 0, 165);
    sky.setColorAt(0.0, QColor(QStringLiteral("#1E3557")));
    sky.setColorAt(0.42, QColor(QStringLiteral("#4E7CB0")));
    sky.setColorAt(0.72, QColor(QStringLiteral("#E8A07A")));
    sky.setColorAt(1.0, QColor(QStringLiteral("#F7D3A8")));
    p.fillRect(0, 0, 320, 165, sky);

    QRadialGradient glow(QPointF(232, 116), 78);
    glow.setColorAt(0.0, QColor(255, 238, 196, 255));
    glow.setColorAt(0.32, QColor(255, 201, 132, 150));
    glow.setColorAt(1.0, QColor(255, 180, 110, 0));
    p.setBrush(glow);
    p.drawEllipse(QPointF(232, 116), 78, 78);
    p.setBrush(QColor(QStringLiteral("#FFEBBE")));
    p.drawEllipse(QPointF(232, 116), 19, 19);

    QPainterPath farRange;
    farRange.moveTo(0, 150);
    farRange.lineTo(58, 96);
    farRange.lineTo(112, 134);
    farRange.lineTo(170, 80);
    farRange.lineTo(232, 138);
    farRange.lineTo(288, 102);
    farRange.lineTo(320, 128);
    farRange.lineTo(320, 172);
    farRange.lineTo(0, 172);
    farRange.closeSubpath();
    p.setBrush(QColor(72, 99, 132, 215));
    p.drawPath(farRange);

    QPainterPath midHills;
    midHills.moveTo(0, 172);
    midHills.cubicTo(58, 138, 108, 160, 162, 148);
    midHills.cubicTo(212, 137, 252, 162, 320, 144);
    midHills.lineTo(320, 184);
    midHills.lineTo(0, 184);
    midHills.closeSubpath();
    p.setBrush(QColor(QStringLiteral("#2E4763")));
    p.drawPath(midHills);

    QLinearGradient lake(0, 166, 0, 216);
    lake.setColorAt(0.0, QColor(QStringLiteral("#3D6188")));
    lake.setColorAt(1.0, QColor(QStringLiteral("#1E3247")));
    p.fillRect(0, 166, 320, 50, lake);

    p.setBrush(QColor(255, 214, 160, 110));
    p.drawRoundedRect(QRectF(210, 174, 46, 5), 2.5, 2.5);
    p.setBrush(QColor(255, 214, 160, 75));
    p.drawRoundedRect(QRectF(218, 186, 30, 4), 2.0, 2.0);

    QPainterPath foreground;
    foreground.moveTo(0, 216);
    foreground.lineTo(0, 190);
    foreground.cubicTo(48, 170, 110, 198, 170, 188);
    foreground.cubicTo(230, 178, 282, 198, 320, 184);
    foreground.lineTo(320, 216);
    foreground.closeSubpath();
    p.setBrush(QColor(QStringLiteral("#111E2C")));
    p.drawPath(foreground);

    // 少量暖色点缀，方便比较色温 / 饱和度 / 黑白效果
    p.setBrush(QColor(QStringLiteral("#E2553D")));
    p.drawEllipse(QPointF(72, 201), 5, 5);
    p.setBrush(QColor(QStringLiteral("#F2C14E")));
    p.drawEllipse(QPointF(88, 197), 3, 3);
    p.setBrush(QColor(QStringLiteral("#4C8DF6")));
    p.drawEllipse(QPointF(112, 202), 2.5, 2.5);
    p.end();
    return img;
}

// 文档类预设专用示例图：白纸、文字行与红色印章，缩略图一眼能看出“拍成扫描件”的效果
QImage makeDocumentScene()
{
    QImage img(320, 216, QImage::Format_ARGB32);
    img.fill(QColor(QStringLiteral("#EAE4D4")));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    QLinearGradient shade(0, 0, 320, 216);
    shade.setColorAt(0.0, QColor(255, 255, 255, 95));
    shade.setColorAt(0.55, QColor(255, 255, 255, 20));
    shade.setColorAt(1.0, QColor(120, 108, 86, 85));
    p.fillRect(img.rect(), shade);

    p.setBrush(QColor(QStringLiteral("#2B2B2B")));
    p.drawRoundedRect(QRectF(30, 26, 116, 11), 3, 3);
    p.setBrush(QColor(QStringLiteral("#4A4A4A")));
    for (int row = 0; row < 7; ++row) {
        const double y = 54 + row * 17;
        const double endX = 30 + ((row % 3 == 2) ? 152.0 : 242.0);
        for (double x = 30; x < endX;) {
            double seg = 16 + ((row * 7 + static_cast<int>(x)) % 9) * 2.4;
            if (x + seg > endX)
                seg = endX - x;
            p.drawRoundedRect(QRectF(x, y, seg, 5.5), 2, 2);
            x += seg + 7;
        }
    }

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(198, 62, 50, 195), 3));
    p.drawEllipse(QPointF(256, 150), 30, 30);
    p.setPen(QPen(QColor(198, 62, 50, 195), 2));
    p.drawEllipse(QPointF(256, 150), 22, 22);
    p.drawLine(QPointF(242, 150), QPointF(270, 150));

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(QStringLiteral("#D9CBA6")));
    QPolygonF fold;
    fold << QPointF(320, 184) << QPointF(320, 216) << QPointF(288, 216);
    p.drawPolygon(fold);
    p.end();
    return img;
}

QPixmap presetThumbnail(FilterKind kind, const QSize &logicalSize)
{
    static QHash<int, QPixmap> cache;
    const int key = static_cast<int>(kind) * 100000 + logicalSize.width() * 100 + logicalSize.height();
    const auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();

    FilterSpec spec;
    spec.kind = kind;
    spec.strength = 100;
    static const QImage landscapeScene = makePresetScene();
    static const QImage documentScene = makeDocumentScene();
    const bool isDoc = kind == FilterKind::DocScan || kind == FilterKind::DocScanBW;
    const QImage filtered = FilterPipeline::applySync(isDoc ? documentScene : landscapeScene, spec);
    const QImage scaled = filtered.scaled(logicalSize * 2, Qt::KeepAspectRatioByExpanding,
                                          Qt::SmoothTransformation);
    const QRect crop((scaled.width() - logicalSize.width() * 2) / 2,
                     (scaled.height() - logicalSize.height() * 2) / 2,
                     logicalSize.width() * 2, logicalSize.height() * 2);
    const QImage cropped = scaled.copy(crop);

    QPixmap pix(logicalSize * 2);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, logicalSize.width() * 2, logicalSize.height() * 2), 14, 14);
    p.setClipPath(clip);
    p.drawImage(0, 0, cropped);
    p.setClipping(false);
    QPen border(QColor(255, 255, 255, 36));
    border.setWidthF(2.0);
    p.setPen(border);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(1, 1, logicalSize.width() * 2 - 2, logicalSize.height() * 2 - 2), 13, 13);
    p.end();
    pix.setDevicePixelRatio(2.0);
    cache.insert(key, pix);
    return pix;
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
        p.setRenderHint(QPainter::Antialiasing, true);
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
    buildLocalTab();
    buildAnnotationTab();
    connect(m_tabs, &QTabWidget::currentChanged, this, &InspectorPanel::tabChanged);
}

void InspectorPanel::buildAnnotationTab()
{
    m_annotPanel = new AnnotationPanel(this);
    m_tabs->addTab(m_annotPanel, QStringLiteral("标注"));
}

void InspectorPanel::setAnnotationView(AnnotationView *view)
{
    if (m_annotPanel)
        m_annotPanel->setView(view);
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
    autoBtn->setCursor(Qt::PointingHandCursor);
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
        p.name = names[i];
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
        connect(p.slider, &QSlider::valueChanged, this, [this, i](int v) {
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
        for (Param &p : m_params) {
            p.slider->setValue(p.defaultValue);
            updateParamLabel(p, p.defaultValue);
        }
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
        b->setCursor(Qt::PointingHandCursor);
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
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(12, 12, 12, 12);
    lay->setSpacing(8);
    m_tabs->addTab(page, QStringLiteral("滤镜"));

    lay->addWidget(sectionLabel(QStringLiteral("分类"), page));
    auto *catGrid = new QGridLayout;
    catGrid->setHorizontalSpacing(6);
    catGrid->setVerticalSpacing(6);
    m_categoryGroup = new QButtonGroup(this);
    const QList<int> cats = FilterLibrary::categories();
    for (int i = 0; i < cats.size(); ++i) {
        auto *b = chipButton(FilterLibrary::categoryName(cats[i]), page, true);
        b->setProperty("category", cats[i]);
        if (cats[i] == FilterLibrary::CatAll)
            b->setChecked(true);
        m_categoryGroup->addButton(b, cats[i]);
        catGrid->addWidget(b, i / 4, i % 4);
    }
    lay->addLayout(catGrid);

    auto *gridHead = new QHBoxLayout;
    gridHead->addWidget(sectionLabel(QStringLiteral("滤镜预设"), page));
    m_filterCountLabel = new QLabel(page);
    m_filterCountLabel->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    gridHead->addStretch();
    gridHead->addWidget(m_filterCountLabel);
    lay->addLayout(gridHead);

    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("filterScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: 0; }"));
    auto *gridHost = new QWidget(scroll);
    gridHost->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *grid = new QGridLayout(gridHost);
    grid->setContentsMargins(0, 0, 4, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    scroll->setWidget(gridHost);
    m_filterScroll = scroll;
    m_filterGridHost = gridHost;
    lay->addWidget(scroll, 1);

    m_filterGroup = new QButtonGroup(this);
    const QList<FilterKind> kinds = FilterLibrary::kinds();
    for (int i = 0; i < kinds.size(); ++i) {
        const FilterKind kind = kinds[i];
        auto *card = new QPushButton(gridHost);
        card->setCheckable(true);
        card->setObjectName(QStringLiteral("filterCard"));
        card->setCursor(Qt::PointingHandCursor);
        card->setProperty("filterKind", static_cast<int>(kind));
        card->setProperty("category", FilterLibrary::categoryOf(kind));
        card->setFixedSize(88, 86);
        card->setStyleSheet(QStringLiteral(
            "QPushButton#filterCard { background: #232730; border: 1px solid #2C323C;"
            "border-radius: 10px; padding: 0; min-height: 84px; max-height: 84px; }"
            "QPushButton#filterCard:hover { background: #282F3B; border-color: #4B6FA8; }"
            "QPushButton#filterCard:checked { background: #24314B; border: 1px solid #4C8DF6; }"));
        auto *cardLay = new QVBoxLayout(card);
        cardLay->setContentsMargins(5, 5, 5, 5);
        cardLay->setSpacing(4);
        auto *thumb = new QLabel(card);
        thumb->setObjectName(QStringLiteral("thumb"));
        thumb->setFixedSize(78, 44);
        thumb->setAlignment(Qt::AlignCenter);
        thumb->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        thumb->setStyleSheet(QStringLiteral("background: transparent; border: 0;"));
        auto *nm = new QLabel(FilterPipeline::filterName(kind), card);
        nm->setObjectName(QStringLiteral("filterName"));
        nm->setAlignment(Qt::AlignCenter);
        nm->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        nm->setStyleSheet(QStringLiteral("font-size: 10px; color: #A6AEBC; background: transparent;"));
        auto *badge = new QLabel(QStringLiteral("✓"), card);
        badge->setObjectName(QStringLiteral("filterCheck"));
        badge->setFixedSize(16, 16);
        badge->setAlignment(Qt::AlignCenter);
        badge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        badge->setStyleSheet(QStringLiteral(
            "background: #4C8DF6; color: #FFFFFF; border-radius: 8px; font-size: 10px; font-weight: 700;"));
        badge->move(64, 4);
        badge->hide();
        cardLay->addWidget(thumb, 0, Qt::AlignCenter);
        cardLay->addWidget(nm);
        m_filterGroup->addButton(card, static_cast<int>(kind));
        grid->addWidget(card, i / 3, i % 3);
        if (kind == FilterKind::None)
            card->setChecked(true);

        connect(card, &QPushButton::clicked, this, [this, kind] {
            m_filterKind = kind;
            refreshFilterSelection();
            emit previewRequested(currentSpec());
        });
    }
    refreshFilterSelection();
    applyCategoryFilter(FilterLibrary::CatAll);

    // 以下控件固定在面板底部，不随预设网格滚动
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

    auto *foot = new QHBoxLayout;
    foot->setSpacing(8);
    auto *resetBtn = new QPushButton(QStringLiteral("恢复原图"), page);
    resetBtn->setCursor(Qt::PointingHandCursor);
    auto *applyBtn = primaryButton(QStringLiteral("应用滤镜"), page);
    foot->addWidget(resetBtn);
    foot->addWidget(applyBtn);
    lay->addLayout(foot);
    connect(resetBtn, &QPushButton::clicked, this, &InspectorPanel::resetOriginalRequested);
    connect(applyBtn, &QPushButton::clicked, this, [this] {
        emit commitRequested(currentSpec(),
                             m_filterKind == FilterKind::None ? QStringLiteral("应用调整")
                                                              : FilterPipeline::filterName(m_filterKind));
    });
    connect(m_categoryGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this,
            [this](QAbstractButton *btn) {
        applyCategoryFilter(m_categoryGroup->id(btn));
        if (m_filterScroll)
            m_filterScroll->verticalScrollBar()->setValue(0);
    });
    // 预设缩略图较耗时，首次切到滤镜标签时再生成，避免拖慢应用启动
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int idx) {
        if (idx == 1 && !m_thumbsBuilt) {
            m_thumbsBuilt = true;
            refreshFilterThumbnails();
        }
    });
}

void InspectorPanel::applyCategoryFilter(int category)
{
    if (!m_filterGroup || !m_filterGridHost)
        return;
    int visible = 0;
    for (QAbstractButton *b : m_filterGroup->buttons()) {
        const bool on = (category == FilterLibrary::CatAll)
                        || (b->property("category").toInt() == category);
        b->setVisible(on);
        if (on)
            ++visible;
    }
    if (m_filterCountLabel)
        m_filterCountLabel->setText(QStringLiteral("%1 款").arg(visible));
    if (m_filterScroll && m_filterScroll->widget())
        m_filterScroll->widget()->adjustSize();
}

void InspectorPanel::buildCropTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(12);
    scroll->setWidget(page);
    m_tabs->addTab(scroll, QStringLiteral("裁剪"));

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

    auto *cropBtn = primaryButton(QStringLiteral("裁剪画面（框选保留区域）"), page);
    lay->addWidget(cropBtn);
    auto *hint = new QLabel(QStringLiteral("「裁剪画面」改变构图范围；下方「调整尺寸」直接修改像素分辨率。"), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px; line-height: 1.7;"));
    lay->addWidget(hint);

    // ---------- 内联调整尺寸（不再弹窗） ----------
    auto *divider = new QFrame(page);
    divider->setObjectName(QStringLiteral("divider"));
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral("background: #2C323C; border: 0;"));
    lay->addWidget(divider);
    lay->addWidget(sectionLabel(QStringLiteral("调整尺寸"), page));

    auto *sizeGrid = new QGridLayout;
    sizeGrid->setHorizontalSpacing(8);
    sizeGrid->setVerticalSpacing(6);
    auto dimLabel = [page](const QString &text) {
        auto *l = new QLabel(text, page);
        l->setStyleSheet(QStringLiteral("color: #8F9AAB; font-size: 11px;"));
        return l;
    };
    m_resizeW = new QSpinBox(page);
    m_resizeW->setObjectName(QStringLiteral("resizeWidth"));
    m_resizeW->setRange(1, 20000);
    m_resizeW->setSuffix(QStringLiteral(" px"));
    m_resizeW->setAccelerated(true);
    m_resizeH = new QSpinBox(page);
    m_resizeH->setObjectName(QStringLiteral("resizeHeight"));
    m_resizeH->setRange(1, 20000);
    m_resizeH->setSuffix(QStringLiteral(" px"));
    m_resizeH->setAccelerated(true);
    sizeGrid->addWidget(dimLabel(QStringLiteral("宽")), 0, 0);
    sizeGrid->addWidget(m_resizeW, 0, 1);
    sizeGrid->addWidget(dimLabel(QStringLiteral("高")), 0, 2);
    sizeGrid->addWidget(m_resizeH, 0, 3);
    sizeGrid->setColumnStretch(1, 1);
    sizeGrid->setColumnStretch(3, 1);
    lay->addLayout(sizeGrid);

    auto *lockRow = new QHBoxLayout;
    lockRow->setSpacing(8);
    m_lockAspect = chipButton(QStringLiteral("锁定宽高比"), page, true);
    m_lockAspect->setObjectName(QStringLiteral("resizeLockRatio"));
    m_lockAspect->setChecked(true);
    lockRow->addWidget(m_lockAspect);
    lockRow->addStretch();
    lay->addLayout(lockRow);

    m_resizeInterp = new QComboBox(page);
    m_resizeInterp->setObjectName(QStringLiteral("resizeInterp"));
    m_resizeInterp->addItem(QStringLiteral("高质量平滑插值"), 1);
    m_resizeInterp->addItem(QStringLiteral("快速插值"), 0);
    lay->addWidget(m_resizeInterp);

    m_resizeInfo = new QLabel(QStringLiteral("当前 —"), page);
    m_resizeInfo->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    lay->addWidget(m_resizeInfo);

    m_applyResize = primaryButton(QStringLiteral("应用尺寸"), page);
    m_applyResize->setObjectName(QStringLiteral("applyResizeButton"));
    lay->addWidget(m_applyResize);

    // ---------- AI 超清放大 ----------
    auto *aiDivider = new QFrame(page);
    aiDivider->setObjectName(QStringLiteral("divider"));
    aiDivider->setFixedHeight(1);
    aiDivider->setStyleSheet(QStringLiteral("background: #2C323C; border: 0;"));
    lay->addWidget(aiDivider);
    lay->addWidget(sectionLabel(QStringLiteral("AI 超清放大"), page));

    m_aiFactor = new QComboBox(page);
    m_aiFactor->setObjectName(QStringLiteral("aiUpscaleFactor"));
    m_aiFactor->addItem(QStringLiteral("4×（模型原生超清）"), 4);
    m_aiFactor->addItem(QStringLiteral("2×（4× 降采样，更细腻）"), 2);
    lay->addWidget(m_aiFactor);

    m_aiInfo = new QLabel(QStringLiteral("当前 —"), page);
    m_aiInfo->setObjectName(QStringLiteral("aiUpscaleInfo"));
    m_aiInfo->setWordWrap(true);
    m_aiInfo->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    lay->addWidget(m_aiInfo);

    m_aiUpscale = primaryButton(QStringLiteral("AI 超清放大"), page);
    m_aiUpscale->setObjectName(QStringLiteral("aiUpscaleButton"));
    m_aiUpscale->setToolTip(QStringLiteral("使用内置 Real-ESRGAN 小模型在本地重建细节，放大后仍可撤销"));
    lay->addWidget(m_aiUpscale);

    auto *aiHint = new QLabel(QStringLiteral("内置 Real-ESRGAN general-x4v3 小模型，本地 CPU 推理、无需联网；大图耗时较长，可先裁剪再放大。"), page);
    aiHint->setWordWrap(true);
    aiHint->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px; line-height: 1.7;"));
    lay->addWidget(aiHint);
    lay->addStretch();

    connect(cropBtn, &QPushButton::clicked, this, [this] {
        emit cropDialogRequested(m_cropRatio, m_outputShape);
    });
    connect(m_ratioGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, [this](QAbstractButton *btn) {
        const int id = m_ratioGroup->id(btn);
        static const double vals[] = {0.0, 1.0, 4.0 / 3.0, 16.0 / 9.0, 0.75};
        if (id >= 0 && id < 5) m_cropRatio = vals[id];
    });

    auto syncSize = [this](bool editedWidth) {
        if (m_sizeUpdating) return;
        if (m_lockAspect && m_lockAspect->isChecked() && m_docSize.width() > 0 && m_docSize.height() > 0) {
            m_sizeUpdating = true;
            const double ratio = static_cast<double>(m_docSize.width()) / m_docSize.height();
            if (editedWidth)
                m_resizeH->setValue(std::max(1, qRound(m_resizeW->value() / ratio)));
            else
                m_resizeW->setValue(std::max(1, qRound(m_resizeH->value() * ratio)));
            m_sizeUpdating = false;
        }
        updateResizeButton();
    };
    connect(m_resizeW, QOverload<int>::of(&QSpinBox::valueChanged), this, [syncSize](int) { syncSize(true); });
    connect(m_resizeH, QOverload<int>::of(&QSpinBox::valueChanged), this, [syncSize](int) { syncSize(false); });
    connect(m_lockAspect, &QPushButton::toggled, this, [this](bool) { updateResizeButton(); });
    connect(m_applyResize, &QPushButton::clicked, this, [this] {
        if (!m_docSize.isValid()) return;
        const QSize target(m_resizeW->value(), m_resizeH->value());
        if (target == m_docSize || target.isEmpty()) return;
        const bool smooth = m_resizeInterp->currentData().toInt() != 0;
        emit resizeRequested(target, smooth);
    });
    connect(m_aiUpscale, &QPushButton::clicked, this, [this] {
        if (!m_docSize.isValid() || m_docSize.isEmpty() || !m_aiFactor) return;
        emit aiUpscaleRequested(m_aiFactor->currentData().toInt());
    });
    connect(m_aiFactor, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateAiUpscaleUi(); });
    updateResizeButton();
    updateAiUpscaleUi();
}

void InspectorPanel::buildLocalTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(10);
    scroll->setWidget(page);
    m_tabs->addTab(scroll, QStringLiteral("局部"));

    auto descLabel = [page](const QString &text) {
        auto *l = new QLabel(text, page);
        l->setWordWrap(true);
        l->setStyleSheet(QStringLiteral("color: #8F9AAB; font-size: 11px; line-height: 1.65;"));
        return l;
    };
    auto tagLabel = [page](const QString &text) {
        auto *l = new QLabel(text, page);
        l->setWordWrap(true);
        l->setStyleSheet(QStringLiteral("color: #6F8FC4; font-size: 10px;"));
        return l;
    };
    auto divider = [page]() {
        auto *line = new QFrame(page);
        line->setFixedHeight(1);
        line->setStyleSheet(QStringLiteral("background: #2C323C; border: 0;"));
        return line;
    };

    // 局部调整
    lay->addWidget(sectionLabel(QStringLiteral("局部调整 · 蒙版"), page));
    lay->addWidget(descLabel(QStringLiteral("用画笔、线性渐变或径向渐变圈定范围，只对圈选区域做模糊、马赛克、提亮/压暗、饱和度、冷暖、锐化或局部黑白。")));
    lay->addWidget(tagLabel(QStringLiteral("画笔 / 线性渐变 / 径向渐变 · 反转蒙版 · 可调强度与羽化")));
    auto *localBtn = primaryButton(QStringLiteral("打开局部调整"), page);
    localBtn->setObjectName(QStringLiteral("openLocalAdjust"));
    lay->addWidget(localBtn);

    lay->addSpacing(2);
    lay->addWidget(divider());
    lay->addSpacing(2);

    // 消除修复
    lay->addWidget(sectionLabel(QStringLiteral("消除修复"), page));
    lay->addWidget(descLabel(QStringLiteral("涂抹要去掉的物体、水印或污点：污点修复平滑扩散，适合小瑕疵；内容识别会从周围纹理复制填充，适合物体和水印。")));
    lay->addWidget(tagLabel(QStringLiteral("污点修复 · 内容识别消除")));
    auto *repairBtn = primaryButton(QStringLiteral("打开消除修复"), page);
    repairBtn->setObjectName(QStringLiteral("openRepair"));
    lay->addWidget(repairBtn);

    lay->addSpacing(2);
    lay->addWidget(divider());
    lay->addSpacing(2);

    // 文档透视校正
    lay->addWidget(sectionLabel(QStringLiteral("文档透视校正"), page));
    lay->addWidget(descLabel(QStringLiteral("拖动四个角对齐纸张边缘，把斜拍的文档拉正为矩形；可同时套用「扫描件·增强」或「扫描件·黑白」，一步得到扫描效果。")));
    lay->addWidget(tagLabel(QStringLiteral("四点透视校正 · 可选扫描增强 / 黑白")));
    auto *perspBtn = primaryButton(QStringLiteral("打开透视校正"), page);
    perspBtn->setObjectName(QStringLiteral("openPerspective"));
    lay->addWidget(perspBtn);

    lay->addStretch();

    connect(localBtn, &QPushButton::clicked, this, &InspectorPanel::localAdjustRequested);
    connect(repairBtn, &QPushButton::clicked, this, &InspectorPanel::repairRequested);
    connect(perspBtn, &QPushButton::clicked, this, &InspectorPanel::perspectiveRequested);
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
    if (m_thumbsBuilt)
        refreshFilterThumbnails();
}

void InspectorPanel::setDocumentSize(const QSize &size)
{
    m_docSize = size;
    if (!m_resizeW || !m_resizeH) return;
    if (size.isEmpty()) {
        m_sizeUpdating = true;
        m_resizeW->setValue(1);
        m_resizeH->setValue(1);
        m_sizeUpdating = false;
        if (m_resizeInfo) m_resizeInfo->setText(QStringLiteral("当前 —"));
        updateResizeButton();
        updateAiUpscaleUi();
        return;
    }
    m_sizeUpdating = true;
    m_resizeW->setRange(1, std::max(20000, size.width() * 4));
    m_resizeH->setRange(1, std::max(20000, size.height() * 4));
    m_resizeW->setValue(size.width());
    m_resizeH->setValue(size.height());
    m_sizeUpdating = false;
    if (m_resizeInfo)
        m_resizeInfo->setText(QStringLiteral("当前 %1 × %2 px").arg(size.width()).arg(size.height()));
    if (m_lockAspect) {
        const double ratio = size.height() > 0
            ? static_cast<double>(size.width()) / size.height() : 1.0;
        m_lockAspect->setToolTip(QStringLiteral("当前比例 %1 : 1").arg(QString::number(ratio, 'f', 2)));
    }
    updateResizeButton();
    updateAiUpscaleUi();
}

void InspectorPanel::updateAiUpscaleUi()
{
    if (!m_aiUpscale || !m_aiInfo || !m_aiFactor) return;
    const int factor = m_aiFactor->currentData().toInt();
    if (!m_docSize.isValid() || m_docSize.isEmpty()) {
        m_aiInfo->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
        m_aiInfo->setText(QStringLiteral("当前 —"));
        m_aiUpscale->setEnabled(false);
        return;
    }
    QString error;
    if (!SuperRes::withinLimits(m_docSize, factor, &error)) {
        m_aiInfo->setStyleSheet(QStringLiteral("color: #E2A85C; font-size: 11px;"));
        m_aiInfo->setText(error);
        m_aiUpscale->setEnabled(false);
        return;
    }
    const QSize out = SuperRes::outputSize(m_docSize, factor);
    m_aiInfo->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    m_aiInfo->setText(QStringLiteral("当前 %1 × %2 → %3 × %4 px（%5×）")
                          .arg(m_docSize.width()).arg(m_docSize.height())
                          .arg(out.width()).arg(out.height()).arg(factor));
    m_aiUpscale->setEnabled(true);
}

void InspectorPanel::updateResizeButton()
{
    if (!m_applyResize || !m_resizeW || !m_resizeH) return;
    const bool valid = m_docSize.isValid() && !m_docSize.isEmpty();
    const QSize target(m_resizeW->value(), m_resizeH->value());
    m_applyResize->setEnabled(valid && target != m_docSize);
}

void InspectorPanel::refreshFilterThumbnails()
{
    if (!m_tabs) return;
    const QList<QPushButton *> cards = m_tabs->findChildren<QPushButton *>(QStringLiteral("filterCard"));
    for (QPushButton *card : cards) {
        auto *label = card->findChild<QLabel *>(QStringLiteral("thumb"));
        if (!label) continue;
        const auto kind = static_cast<FilterKind>(card->property("filterKind").toInt());
        label->setPixmap(presetThumbnail(kind, label->size()));
    }
}

void InspectorPanel::refreshFilterSelection()
{
    if (!m_filterGroup) return;
    for (QAbstractButton *b : m_filterGroup->buttons()) {
        const bool on = b->isChecked();
        if (auto *name = b->findChild<QLabel *>(QStringLiteral("filterName"))) {
            name->setStyleSheet(on
                ? QStringLiteral("font-size: 10px; color: #FFFFFF; font-weight: 600; background: transparent;")
                : QStringLiteral("font-size: 10px; color: #A6AEBC; background: transparent;"));
        }
        if (auto *badge = b->findChild<QLabel *>(QStringLiteral("filterCheck")))
            badge->setVisible(on);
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
    if (m_strengthSlider) {
        m_strengthSlider->setValue(100);
        if (m_strengthLabel) m_strengthLabel->setText(QStringLiteral("100%"));
    }
    m_filterKind = FilterKind::None;
    if (m_filterGroup) {
        for (QAbstractButton *b : m_filterGroup->buttons())
            b->setChecked(m_filterGroup->id(b) == static_cast<int>(FilterKind::None));
    }
    m_updating = false;
    refreshFilterSelection();
}

int InspectorPanel::selectedTab() const { return m_tabs ? m_tabs->currentIndex() : 0; }
void InspectorPanel::setSelectedTab(int index) { if (m_tabs) m_tabs->setCurrentIndex(index); }

bool InspectorPanel::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonDblClick) {
        for (int i = 0; i < m_params.size(); ++i) {
            if (m_params[i].slider == obj) {
                m_params[i].slider->setValue(m_params[i].defaultValue);
                updateParamLabel(m_params[i], m_params[i].defaultValue);
                emit previewRequested(currentSpec());
                emit commitRequested(currentSpec(), QStringLiteral("重置%1").arg(m_params[i].name));
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}
