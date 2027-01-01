/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mainwindow.h"
#include "canvaswidget.h"
#include "inspectorpanel.h"
#include "dialogs.h"
#include "localdialogs.h"
#include "core/superres.h"
#include "annotationview.h"
#include "annotationpanel.h"
#include "core/shortcuts.h"
#include "core/imageio.h"
#include "core/undocontroller.h"
#include "icons.h"
#include "theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressDialog>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QShortcut>
#include <QStackedLayout>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QWindow>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

const QColor kIconIdle("#A6AEBC");
const QColor kIconActive("#9DC0FF");

QToolButton *toolBtn(const QString &iconName, const QString &tip, QWidget *parent,
                     const QString &objectName = QString())
{
    auto *b = new QToolButton(parent);
    b->setIcon(ui::icon(iconName, kIconIdle));
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFixedSize(32, 32);
    b->setIconSize(QSize(18, 18));
    if (!objectName.isEmpty()) b->setObjectName(objectName);
    if (objectName == QLatin1String("hdr")) b->setProperty("hdr", true);
    return b;
}

QLabel *label(const QString &text, QWidget *parent, const QString &style = QString())
{
    auto *l = new QLabel(text, parent);
    if (!style.isEmpty()) l->setStyleSheet(style);
    return l;
}

QPoint globalPos(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition().toPoint();
#else
    return event->globalPos();
#endif
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent)
    , m_undo(new UndoController(50, this))
    , m_toastTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowTitle(QStringLiteral("简单图像处理"));
    setWindowIcon(QIcon(ui::icon(QStringLiteral("filter"), theme::accentColor()).pixmap(32, 32)));
    // 初始窗口按可用屏幕区域收敛，避免高分屏缩放或小屏幕上窗口超出屏幕导致右侧/右上角被裁切
    QRect avail(0, 0, 1280, 800);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        avail = screen->availableGeometry();
    const int initialW = std::max(800, std::min(1280, avail.width() - 80));
    const int initialH = std::max(560, std::min(800, avail.height() - 100));
    setMinimumSize(std::min(920, initialW), std::min(600, initialH));
    resize(initialW, initialH);
    {
        QRect geo(QPoint(0, 0), QSize(initialW, initialH));
        geo.moveCenter(avail.center());
        move(geo.topLeft());
    }
    setStyleSheet(theme::qss() + QStringLiteral(
        "QWidget#mainWindow { background: #181A1F; border: 1px solid #353B46; }"
        "QToolButton[rail='true'] { background: transparent; border: 1px solid transparent;"
        "border-radius: 10px; color: #A6AEBC; font-size: 11px; padding: 4px 0; }"
        "QToolButton[rail='true']:hover { background: #313640; color: #EEF0F4; }"
        "QToolButton[rail='true']:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"
        "QToolButton[hdr='true'] { background: transparent; border: 1px solid transparent;"
        "border-radius: 6px; padding: 0; }"
        "QToolButton[hdr='true']:hover { background: #313640; }"
        "QToolButton[hdr='true']:checked { background: #2A3D5C; border: 1px solid #4C8DF6; }"
        "QToolButton[hdr='true']:disabled { opacity: 0.35; }"
        "QPushButton#hdr { background: transparent; border: 1px solid transparent;"
        "border-radius: 6px; padding: 0 10px; min-height: 30px; font-size: 12px; color: #A6AEBC; }"
        "QPushButton#hdr:hover { background: #313640; color: #EEF0F4; }"
        "QLabel[pill='true'] { background: #272B33; border: 1px solid #2A2F38;"
        "border-radius: 6px; padding: 4px 10px; font-size: 11px; color: #A6AEBC; }"
        "QLabel#titlebar { background: #20232A; border-bottom: 1px solid #353B46; }"
        "QLabel#canvasBar { background: #20232A; border-bottom: 1px solid #353B46; }"
        "QLabel#statusBar { background: #20232A; border-top: 1px solid #353B46; color: #717A89; font-size: 11px; }"
        "QLabel#railBg { background: #20232A; border-right: 1px solid #353B46; }"
        "QLabel#inspectorBg { background: #20232A; border-left: 1px solid #353B46; }"
        "QLabel#crumb { font-size: 12px; color: #A6AEBC; }"
        "QLabel#crumb b { color: #EEF0F4; font-weight: 600; }"
        "QLabel#toast { background: #26332D; color: #B8F0D2; border: 1px solid #2E6B4C;"
        "border-radius: 6px; padding: 8px 14px; font-size: 12px; }"
        "QLabel#toast[error='true'] { background: #352527; color: #FFC7C7; border: 1px solid #7A3E42; }"
    ));

    buildUi();
    bindShortcuts();
    setEditingEnabled(false);
    updateStatus();

    connect(m_undo, &UndoController::imageChanged, this, &MainWindow::onUndoImageChanged);
    connect(m_undo, &UndoController::stateChanged, this, [this](bool, bool, int) { updateStatus(); });
    connect(FilterPipeline::instance(), &FilterPipeline::resultReady,
            this, &MainWindow::onFilterResult);
    connect(FilterPipeline::instance(), &FilterPipeline::runningChanged, this, [this](bool running) {
        if (running) m_statusLabel->setText(QStringLiteral("处理中… 可继续调节，仅显示最新结果"));
        else updateStatus();
    });
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---------- 标题栏 48px ----------
    auto *titlebar = new QWidget(this);
    titlebar->setObjectName(QStringLiteral("titlebar"));
    titlebar->setFixedHeight(48);
    auto *tb = new QHBoxLayout(titlebar);
    tb->setContentsMargins(16, 0, 12, 0);
    tb->setSpacing(8);

    auto *brandIcon = new QLabel(titlebar);
    brandIcon->setFixedSize(24, 24);
    brandIcon->setPixmap(ui::icon(QStringLiteral("filter"), Qt::white).pixmap(20, 20));
    brandIcon->setStyleSheet(QStringLiteral("background: #4C8DF6; border-radius: 7px;"));
    brandIcon->setAlignment(Qt::AlignCenter);
    tb->addWidget(brandIcon);
    tb->addWidget(label(QStringLiteral("简单图像处理"), titlebar,
                        QStringLiteral("font-weight: 600; font-size: 13px; color: #EEF0F4;")));

    m_fileName = label(QStringLiteral("未打开图片"), titlebar,
                       QStringLiteral("background: #272B33; border: 1px solid #2A2F38;"
                                      "border-radius: 6px; padding: 4px 10px; font-size: 11px; color: #A6AEBC;"));
    m_fileMeta = label(QString(), titlebar, QStringLiteral("color: #717A89; font-size: 11px;"));
    tb->addWidget(m_fileName);
    tb->addWidget(m_fileMeta);
    tb->addStretch();

    m_undoBtn = toolBtn(QStringLiteral("undo"), QStringLiteral("撤销 (Ctrl+Z)"), titlebar, QStringLiteral("hdr"));
    m_undoBtn->setObjectName(QStringLiteral("undoButton"));
    m_redoBtn = toolBtn(QStringLiteral("redo"), QStringLiteral("重做 (Ctrl+Shift+Z)"), titlebar, QStringLiteral("hdr"));
    m_redoBtn->setObjectName(QStringLiteral("redoButton"));
    m_compareBtn = toolBtn(QStringLiteral("compare"), QStringLiteral("按住 Space 对比原图"), titlebar, QStringLiteral("hdr"));
    m_compareBtn->setCheckable(true);
    tb->addWidget(m_undoBtn);
    tb->addWidget(m_redoBtn);
    auto *sep = new QLabel(titlebar);
    sep->setObjectName(QStringLiteral("separator"));
    sep->setFixedSize(1, 20);
    tb->addWidget(sep);
    tb->addWidget(m_compareBtn);

    auto *helpBtn = new QPushButton(QStringLiteral("? 帮助"), titlebar);
    helpBtn->setFlat(true);
    helpBtn->setObjectName(QStringLiteral("hdr"));
    helpBtn->setCursor(Qt::PointingHandCursor);
    helpBtn->setFixedHeight(32);
    helpBtn->setToolTip(QStringLiteral("快捷键与帮助 (F1)"));
    tb->addWidget(helpBtn);
    connect(helpBtn, &QPushButton::clicked, this, [this] {
        HelpDialog dlg(this);
        dlg.exec();
    });

    auto *winMin = toolBtn(QStringLiteral("min"), QStringLiteral("最小化"), titlebar, QStringLiteral("hdr"));
    auto *winMax = toolBtn(QStringLiteral("max"), QStringLiteral("最大化 / 还原"), titlebar, QStringLiteral("hdr"));
    auto *winClose = toolBtn(QStringLiteral("close"), QStringLiteral("关闭"), titlebar, QStringLiteral("hdr"));
    tb->addSpacing(4);
    tb->addWidget(winMin);
    tb->addWidget(winMax);
    tb->addWidget(winClose);
    connect(winMin, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(winMax, &QToolButton::clicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    connect(winClose, &QToolButton::clicked, this, &QWidget::close);
    root->addWidget(titlebar);

    // ---------- 主体三栏 ----------
    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    // 左侧工具轨 76px
    auto *rail = new QWidget(this);
    rail->setObjectName(QStringLiteral("railBg"));
    rail->setFixedWidth(76);
    auto *railLay = new QVBoxLayout(rail);
    railLay->setContentsMargins(8, 14, 8, 14);
    railLay->setSpacing(6);
    railLay->setAlignment(Qt::AlignTop | Qt::AlignHCenter);

    auto makeRail = [this, rail](const QString &ic, const QString &txt, bool checkable) {
        auto *b = new QToolButton(rail);
        b->setProperty("rail", true);
        b->setIcon(ui::icon(ic));
        b->setIconSize(QSize(22, 22));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setText(txt);
        b->setCheckable(checkable);
        b->setFixedSize(60, 60);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    m_railOpen = makeRail(QStringLiteral("open"), QStringLiteral("打开"), false);
    auto *railAdjust = makeRail(QStringLiteral("adjust"), QStringLiteral("调整"), true);
    auto *railFilter = makeRail(QStringLiteral("filter"), QStringLiteral("滤镜"), true);
    auto *railCrop = makeRail(QStringLiteral("crop"), QStringLiteral("裁剪"), true);
    auto *railLocal = makeRail(QStringLiteral("local"), QStringLiteral("局部"), true);
    auto *railAnnot = makeRail(QStringLiteral("annotate"), QStringLiteral("标注"), true);
    m_railExport = makeRail(QStringLiteral("export"), QStringLiteral("导出"), false);
    m_railGroup = new QButtonGroup(this);
    m_railGroup->addButton(railAdjust, 0);
    m_railGroup->addButton(railFilter, 1);
    m_railGroup->addButton(railCrop, 2);
    m_railGroup->addButton(railLocal, 3);
    m_railGroup->addButton(railAnnot, 4);
    railAdjust->setChecked(true);
    railLay->addWidget(m_railOpen);
    railLay->addWidget(railAdjust);
    railLay->addWidget(railFilter);
    railLay->addWidget(railCrop);
    railLay->addWidget(railLocal);
    railLay->addWidget(railAnnot);
    auto *railSep = new QLabel(rail);
    railSep->setObjectName(QStringLiteral("separator"));
    railSep->setFixedSize(36, 1);
    railLay->addWidget(railSep, 0, Qt::AlignHCenter);
    railLay->addWidget(m_railExport);
    railLay->addStretch();

    connect(m_railOpen, &QToolButton::clicked, this, &MainWindow::openFileDialog);
    connect(m_railExport, &QToolButton::clicked, this, &MainWindow::exportImage);
    connect(m_railGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked),
            this, [this](QAbstractButton *btn) { m_inspector->setSelectedTab(m_railGroup->id(btn)); });
    body->addWidget(rail);

    // 中央画布
    auto *canvasCol = new QWidget(this);
    auto *colLay = new QVBoxLayout(canvasCol);
    colLay->setContentsMargins(0, 0, 0, 0);
    colLay->setSpacing(0);

    auto *canvasBar = new QWidget(canvasCol);
    canvasBar->setObjectName(QStringLiteral("canvasBar"));
    canvasBar->setFixedHeight(44);
    auto *cb = new QHBoxLayout(canvasBar);
    cb->setContentsMargins(16, 0, 12, 0);
    cb->setSpacing(8);
    m_crumb = label(QStringLiteral("工作台 / <b>等待打开图片</b>"), canvasBar, QStringLiteral(""));
    m_crumb->setObjectName(QStringLiteral("crumb"));
    cb->addWidget(m_crumb);
    cb->addStretch();

    m_checkerBtn = toolBtn(QStringLiteral("grid"), QStringLiteral("棋盘格背景"), canvasBar, QStringLiteral("hdr"));
    m_checkerBtn->setCheckable(true);
    m_checkerBtn->setChecked(true);
    cb->addWidget(m_checkerBtn);

    auto *zoomIn = toolBtn(QStringLiteral("minus"), QStringLiteral("缩小 (Ctrl+-)"), canvasBar, QStringLiteral("hdr"));
    m_zoomLabel = label(QStringLiteral("100%"), canvasBar,
                        QStringLiteral("min-width: 52px; text-align: center; font-size: 12px; color: #EEF0F4;"));
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    auto *zoomOut = toolBtn(QStringLiteral("plus"), QStringLiteral("放大 (Ctrl+=)"), canvasBar, QStringLiteral("hdr"));
    auto *fitBtn = new QPushButton(QStringLiteral("适应窗口"), canvasBar);
    fitBtn->setFlat(true);
    auto *actualBtn = new QPushButton(QStringLiteral("100%"), canvasBar);
    actualBtn->setFlat(true);
    cb->addWidget(zoomIn);
    cb->addWidget(m_zoomLabel);
    cb->addWidget(zoomOut);
    cb->addWidget(fitBtn);
    cb->addWidget(actualBtn);
    colLay->addWidget(canvasBar);

    auto *stage = new QWidget(canvasCol);
    m_stageStack = new QStackedLayout(stage);
    m_stageStack->setContentsMargins(0, 0, 0, 0);
    m_canvas = new CanvasWidget(stage);
    m_stageStack->addWidget(m_canvas);
    m_annotView = new AnnotationView(stage);
    m_stageStack->addWidget(m_annotView);

    // 空状态引导（F01）
    m_emptyWidget = new QWidget(stage);
    m_emptyWidget->setStyleSheet(QStringLiteral("background: #15171C;"));
    auto *emptyLay = new QVBoxLayout(m_emptyWidget);
    emptyLay->setAlignment(Qt::AlignCenter);
    auto *dropzone = new QFrame(m_emptyWidget);
    dropzone->setObjectName(QStringLiteral("dropzone"));
    dropzone->setFixedWidth(520);
    dropzone->setStyleSheet(QStringLiteral(
        "QFrame#dropzone { background: #1B1E24; border: 1.5px dashed #3E4653; border-radius: 14px; }"
        "QFrame#dropzone QLabel { background: transparent; }"));
    auto *dz = new QVBoxLayout(dropzone);
    dz->setContentsMargins(40, 40, 40, 40);
    dz->setSpacing(14);
    dz->setAlignment(Qt::AlignCenter);
    auto *ill = new QLabel(dropzone);
    ill->setFixedSize(88, 88);
    ill->setAlignment(Qt::AlignCenter);
    ill->setPixmap(ui::icon(QStringLiteral("filter"), theme::accentColor()).pixmap(44, 44));
    ill->setStyleSheet(QStringLiteral("background: #272B33; border: 1px solid #353B46; border-radius: 22px;"));
    dz->addWidget(ill, 0, Qt::AlignCenter);
    auto *dt = label(QStringLiteral("拖入图片，或点击打开"), dropzone,
                     QStringLiteral("font-size: 20px; font-weight: 600; color: #EEF0F4;"));
    dt->setAlignment(Qt::AlignCenter);
    dz->addWidget(dt);
    auto *dd = label(QStringLiteral("支持一键调色、滤镜、裁剪与导出，所有操作可随时撤销"), dropzone,
                     QStringLiteral("font-size: 13px; color: #A6AEBC;"));
    dd->setAlignment(Qt::AlignCenter);
    dz->addWidget(dd);
    auto *openBtn = new QPushButton(QStringLiteral("打开图片"), dropzone);
    openBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: #4C8DF6; color: #FFFFFF; border: 1px solid #4C8DF6;"
        "border-radius: 6px; font-weight: 600; font-size: 13px; }"
        "QPushButton:hover { background: #5D9BFA; }"));
    openBtn->setFixedSize(140, 38);
    openBtn->setCursor(Qt::PointingHandCursor);
    dz->addWidget(openBtn, 0, Qt::AlignCenter);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::openFileDialog);
    auto *fmt = label(QStringLiteral("支持 JPG / PNG / WebP / BMP / TIFF · 单张最大 100 MB"), dropzone,
                      QStringLiteral("font-size: 11px; color: #717A89;"));
    fmt->setAlignment(Qt::AlignCenter);
    dz->addWidget(fmt);
    emptyLay->addWidget(dropzone, 0, Qt::AlignCenter);
    auto *tips = label(QStringLiteral("<b>Ctrl O</b> 打开图片　　<b>Ctrl V</b> 粘贴剪贴板图片　　<b>F1</b> 查看全部快捷键"),
                       m_emptyWidget, QStringLiteral("color: #717A89; font-size: 12px;"));
    tips->setAlignment(Qt::AlignCenter);
    emptyLay->addSpacing(26);
    emptyLay->addWidget(tips);
    m_stageStack->addWidget(m_emptyWidget);
    m_stageStack->setCurrentWidget(m_emptyWidget);
    colLay->addWidget(stage, 1);

    // 底部状态栏 40px
    auto *status = new QWidget(canvasCol);
    status->setObjectName(QStringLiteral("statusBar"));
    status->setFixedHeight(40);
    auto *sb = new QHBoxLayout(status);
    sb->setContentsMargins(16, 0, 16, 0);
    sb->setSpacing(12);
    m_statusLabel = label(QStringLiteral("就绪"), status);
    sb->addWidget(m_statusLabel);
    sb->addStretch();
    m_historyLabel = label(QStringLiteral("历史 0 / 50"), status);
    m_sizeLabel = label(QStringLiteral("—"), status);
    m_statusZoom = label(QStringLiteral("100%"), status,
                         QStringLiteral("color: #717A89; font-size: 11px;"));
    sb->addWidget(m_historyLabel);
    sb->addWidget(label(QStringLiteral("·"), status));
    sb->addWidget(m_sizeLabel);
    sb->addWidget(label(QStringLiteral("·"), status));
    sb->addWidget(m_statusZoom);
    colLay->addWidget(status);

    body->addWidget(canvasCol, 1);
    m_inspector = new InspectorPanel(this);
    body->addWidget(m_inspector);
    root->addLayout(body);

    // 标注页 ↔ 标注画布
    m_inspector->setAnnotationView(m_annotView);
    if (auto *ap = m_inspector->annotationPanel())
        connect(ap, &AnnotationPanel::bakeRequested, this, &MainWindow::bakeAnnotation);
    connect(m_annotView, &AnnotationView::stateChanged, this, [this] {
        if (m_annotationMode) updateStatus();
    });
    connect(m_annotView, &AnnotationView::historyChanged, this, [this] {
        if (m_annotationMode) updateStatus();
    });

    // Toast 浮层
    m_toast = label(QString(), this, QStringLiteral(""));
    m_toast->setObjectName(QStringLiteral("toast"));
    m_toast->hide();

    // 画布交互连接
    connect(m_canvas, &CanvasWidget::zoomChanged, this, [this](int pct) {
        const QString txt = QStringLiteral("%1%").arg(pct);
        m_zoomLabel->setText(txt);
        m_statusZoom->setText(txt);
    });
    connect(m_canvas, &CanvasWidget::fileDropped, this, &MainWindow::openImage);
    connect(m_checkerBtn, &QToolButton::toggled, m_canvas, &CanvasWidget::setCheckerboard);
    connect(zoomIn, &QToolButton::clicked, m_canvas, &CanvasWidget::zoomOut);
    connect(zoomOut, &QToolButton::clicked, m_canvas, &CanvasWidget::zoomIn);
    connect(fitBtn, &QPushButton::clicked, m_canvas, &CanvasWidget::fitWindow);
    connect(actualBtn, &QPushButton::clicked, m_canvas, &CanvasWidget::actualSize);
    connect(m_compareBtn, &QToolButton::toggled, this, &MainWindow::toggleCompare);
    connect(m_undoBtn, &QToolButton::clicked, this, [this] {
        if (m_annotationMode) m_annotView->undo(); else m_undo->undo();
    });
    connect(m_redoBtn, &QToolButton::clicked, this, [this] {
        if (m_annotationMode) m_annotView->redo(); else m_undo->redo();
    });

    // 属性面板交互连接
    connect(m_inspector, &InspectorPanel::tabChanged, this, [this](int idx) {
        if (auto *b = m_railGroup->button(idx)) b->setChecked(true);
        if (m_annotationMode && idx != 4)
            finishAnnotationMode(); // 离开标注页：自动合并未提交的标注
        if (idx == 2 || idx == 3) flushInspectorSession(); // 裁剪/局部工具前先落定/还原属性面板的未提交预览
        static const QStringList names = {
            QStringLiteral("基础调整"), QStringLiteral("滤镜"), QStringLiteral("裁剪"),
            QStringLiteral("局部"), QStringLiteral("标注")
        };
        m_crumb->setText(QStringLiteral("工作台 / <b>%1</b>").arg(
            idx >= 0 && idx < names.size() ? names.at(idx) : QStringLiteral("编辑")));
        if (idx == 4 && !m_annotationMode)
            enterAnnotationMode();
    });
    connect(m_inspector, &InspectorPanel::previewRequested, this, [this](const FilterSpec &spec) {
        if (m_committed.isNull()) return;
        if (FilterPipeline::isNeutral(spec)) {
            // 所有参数回到默认：直接展示当前编辑基准（无叠加、无量化误差）
            FilterPipeline::instance()->cancelPending();
            m_commitTaskId = 0;
            const QImage base = m_editSession ? m_editBase : m_committed;
            m_current = base;
            m_canvas->setImage(base);
            updateStatus();
            return;
        }
        if (!m_editSession) {
            m_editBase = m_committed;
            m_editSession = true;
        }
        m_commitTaskId = 0;
        FilterPipeline::instance()->request(m_editBase, spec);
    });
    connect(m_inspector, &InspectorPanel::commitRequested, this,
            [this](const FilterSpec &spec, const QString &label) {
        if (m_committed.isNull()) return;
        if (FilterPipeline::isNeutral(spec)) {
            // 参数复位提交：把图像精确恢复到编辑基准
            FilterPipeline::instance()->cancelPending();
            m_commitTaskId = 0;
            const QImage base = m_editSession ? m_editBase : m_committed;
            if (base != m_committed) {
                pushUndo(m_committed, base, label);
                m_committed = base;
                m_dirty = (m_committed != m_original);
            }
            m_current = base;
            m_canvas->setImage(base);
            endEditSession();
            m_inspector->setSourceImage(m_original);
            updateStatus();
            return;
        }
        if (!m_editSession) {
            m_editBase = m_committed;
            m_editSession = true;
        }
        m_commitTaskId = FilterPipeline::instance()->request(m_editBase, spec);
        m_pendingCommitLabel = label;
    });
    connect(m_inspector, &InspectorPanel::resetOriginalRequested, this, [this] {
        if (m_original.isNull()) return;
        flushInspectorSession();
        if (m_committed == m_original) {
            m_canvas->setImage(m_original);
            m_current = m_original;
            m_inspector->setSourceImage(m_original);
            showToast(QStringLiteral("当前已经是原图"));
            return;
        }
        commitImage(m_original, QStringLiteral("恢复原图"));
        m_inspector->setSourceImage(m_original);
        showToast(QStringLiteral("已恢复原图，可按 Ctrl+Z 撤销"));
    });
    connect(m_inspector, &InspectorPanel::rotateRequested, this, [this](int angle) {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        QTransform t;
        t.rotate(angle);
        commitImage(m_committed.transformed(t, Qt::SmoothTransformation),
                    angle < 0 ? QStringLiteral("左转 90°") : QStringLiteral("右转 90°"));
    });
    connect(m_inspector, &InspectorPanel::flipRequested, this, [this](Qt::Orientation o) {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        commitImage(m_committed.mirrored(o == Qt::Horizontal, o == Qt::Vertical),
                    o == Qt::Horizontal ? QStringLiteral("水平翻转") : QStringLiteral("垂直翻转"));
    });
    connect(m_inspector, &InspectorPanel::cropDialogRequested, this,
            [this](double ratio, CropShape shape) {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        CropDialog dlg(m_committed, ratio, shape, this);
        if (dlg.exec() == QDialog::Accepted) {
            const QImage result = dlg.croppedImage();
            if (!result.isNull()) commitImage(result, QStringLiteral("裁剪画面"));
        }
    });
    connect(m_inspector, &InspectorPanel::localAdjustRequested, this, [this] {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        LocalAdjustDialog dlg(m_committed, this);
        if (dlg.exec() == QDialog::Accepted) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const QImage result = dlg.applyTo(m_committed);
            QApplication::restoreOverrideCursor();
            if (!result.isNull() && result != m_committed)
                commitImage(result, QStringLiteral("局部调整"));
        }
    });
    connect(m_inspector, &InspectorPanel::repairRequested, this, [this] {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        RepairDialog dlg(m_committed, this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        if (dlg.isAiMode()) {
            QProgressDialog prog(QStringLiteral("准备 AI 智能消除…"), QStringLiteral("取消"), 0, 0, this);
            prog.setWindowTitle(QStringLiteral("AI 智能消除"));
            prog.setWindowModality(Qt::WindowModal);
            prog.setMinimumDuration(0);
            prog.setAutoClose(false);
            prog.setAutoReset(false);
            prog.setValue(0);
            prog.show();
            QApplication::setOverrideCursor(Qt::BusyCursor);
            const QImage result = dlg.applyTo(
                m_committed, [&prog](int done, int total) {
                    if (done == 0)
                        prog.setMaximum(std::max(1, total));
                    prog.setValue(done);
                    prog.setLabelText(done >= total
                        ? QStringLiteral("正在合成结果…")
                        : QStringLiteral("AI 智能消除中… 已处理 %1 / %2 块").arg(done).arg(total));
                    QCoreApplication::processEvents();
                    return !prog.wasCanceled();
                });
            QApplication::restoreOverrideCursor();
            prog.close();
            if (prog.wasCanceled())
                return;
            if (!dlg.aiError().isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("AI 智能消除失败"), dlg.aiError());
                return;
            }
            if (!result.isNull() && result != m_committed)
                commitImage(result, QStringLiteral("AI 智能消除"));
            return;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const QImage result = dlg.applyTo(m_committed);
        QApplication::restoreOverrideCursor();
        if (!result.isNull() && result != m_committed)
            commitImage(result, QStringLiteral("消除修复"));
    });
    connect(m_inspector, &InspectorPanel::perspectiveRequested, this, [this] {
        if (m_committed.isNull()) return;
        flushInspectorSession();
        PerspectiveDialog dlg(m_committed, this);
        if (dlg.exec() == QDialog::Accepted) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const QImage result = dlg.applyTo(m_committed);
            QApplication::restoreOverrideCursor();
            if (!result.isNull() && result != m_committed)
                commitImage(result, QStringLiteral("透视校正"));
        }
    });
    connect(m_inspector, &InspectorPanel::resizeRequested, this,
            [this](const QSize &size, bool smooth) {
        if (m_committed.isNull() || !size.isValid() || size.isEmpty()) return;
        flushInspectorSession();
        if (size == m_committed.size()) return;
        const QImage result = m_committed.scaled(
            size, Qt::IgnoreAspectRatio,
            smooth ? Qt::SmoothTransformation : Qt::FastTransformation);
        commitImage(result, QStringLiteral("调整尺寸"));
    });
    connect(m_inspector, &InspectorPanel::aiUpscaleRequested, this,
            [this](int factor) { runAiUpscale(factor); });
}

void MainWindow::runAiUpscale(int factor)
{
    if (m_committed.isNull() || m_annotationMode)
        return;
    flushInspectorSession();

    QString limitError;
    if (!SuperRes::withinLimits(m_committed.size(), factor, &limitError)) {
        QMessageBox::warning(this, QStringLiteral("AI 超清放大"), limitError);
        return;
    }
    const QSize outSize = SuperRes::outputSize(m_committed.size(), factor);
    const qint64 inPixels = static_cast<qint64>(m_committed.width()) * m_committed.height();
    if (inPixels > 1500000) {
        const auto ret = QMessageBox::question(
            this, QStringLiteral("AI 超清放大"),
            QStringLiteral("当前图片 %1 × %2 将放大到 %3 × %4。\n"
                           "本地 CPU 推理大图可能需要数分钟，期间可随时取消；建议先裁剪到需要的区域再放大。\n\n是否继续？")
                .arg(m_committed.width()).arg(m_committed.height())
                .arg(outSize.width()).arg(outSize.height()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes)
            return;
    }

    QProgressDialog dlg(QStringLiteral("准备 AI 超清放大…"), QStringLiteral("取消"), 0, 0, this);
    dlg.setWindowTitle(QStringLiteral("AI 超清放大"));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(0);
    dlg.setAutoClose(false);
    dlg.setAutoReset(false);
    dlg.setValue(0);
    dlg.show();

    QApplication::setOverrideCursor(Qt::BusyCursor);
    const SuperResResult res = SuperRes::instance().upscale(
        m_committed, SuperResOptions{factor},
        [&dlg](int done, int total) {
            if (done == 0)
                dlg.setMaximum(std::max(1, total));
            dlg.setValue(done);
            if (done >= total)
                dlg.setLabelText(QStringLiteral("正在合成结果…"));
            else if (done == 0)
                dlg.setLabelText(QStringLiteral("正在初始化推理…"));
            else
                dlg.setLabelText(QStringLiteral("AI 超清放大中… 已处理 %1 / %2 块").arg(done).arg(total));
            QCoreApplication::processEvents();
            return !dlg.wasCanceled();
        });
    QApplication::restoreOverrideCursor();
    dlg.close();

    if (res.cancelled)
        return;
    if (!res.ok) {
        QMessageBox::warning(this, QStringLiteral("AI 超清放大失败"), res.error);
        return;
    }
    commitImage(res.image, QStringLiteral("AI 超清放大"));
    if (m_canvas)
        m_canvas->fitWindow();
}

void MainWindow::bindShortcuts()
{
    auto add = [this](const char *key, std::function<void()> fn) {
        auto *sc = new QShortcut(QKeySequence(QString::fromLatin1(key)), this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, fn);
    };
    add(Shortcuts::Open,       [this] { openFileDialog(); });
    add(Shortcuts::Paste,      [this] { pasteImage(); });
    add(Shortcuts::Export,     [this] { exportImage(); });
    add(Shortcuts::Undo,       [this] {
        if (m_annotationMode) m_annotView->undo(); else m_undo->undo();
    });
    add(Shortcuts::Redo,       [this] {
        if (m_annotationMode) m_annotView->redo(); else m_undo->redo();
    });
    add(Shortcuts::RedoAlt,    [this] {
        if (m_annotationMode) m_annotView->redo(); else m_undo->redo();
    });
    add(Shortcuts::Reset,      [this] {
        if (m_annotationMode || m_original.isNull()) return;
        flushInspectorSession();
        if (m_committed != m_original) {
            commitImage(m_original, QStringLiteral("恢复原图"));
            m_inspector->setSourceImage(m_original);
            showToast(QStringLiteral("已恢复原图，可按 Ctrl+Z 撤销"));
        } else {
            m_canvas->setImage(m_original);
            m_current = m_original;
            showToast(QStringLiteral("当前已经是原图"));
        }
    });
    add(Shortcuts::ZoomIn,     [this] { m_canvas->zoomIn(); });
    add(Shortcuts::ZoomOut,    [this] { m_canvas->zoomOut(); });
    add(Shortcuts::FitWindow,  [this] { m_canvas->fitWindow(); });
    add(Shortcuts::ActualSize, [this] { m_canvas->actualSize(); });
    add(Shortcuts::RotateLeft, [this] {
        if (m_committed.isNull() || m_annotationMode) return;
        flushInspectorSession();
        QTransform t; t.rotate(-90);
        commitImage(m_committed.transformed(t, Qt::SmoothTransformation), QStringLiteral("左转 90°"));
    });
    add(Shortcuts::RotateRight,[this] {
        if (m_committed.isNull() || m_annotationMode) return;
        flushInspectorSession();
        QTransform t; t.rotate(90);
        commitImage(m_committed.transformed(t, Qt::SmoothTransformation), QStringLiteral("右转 90°"));
    });
    add(Shortcuts::Help,       [this] { HelpDialog dlg(this); dlg.exec(); });
    add(Shortcuts::Quit,       [this] { close(); });
}

void MainWindow::setEditingEnabled(bool enabled)
{
    for (QAbstractButton *b : m_railGroup->buttons()) b->setEnabled(enabled);
    m_railExport->setEnabled(enabled);
    m_compareBtn->setEnabled(enabled);
    m_undoBtn->setEnabled(m_undo->canUndo());
    m_redoBtn->setEnabled(m_undo->canRedo());
    m_inspector->setEnabledEditing(enabled);
    m_inspector->setEnabled(enabled);
}

void MainWindow::openImage(const QString &path)
{
    if (path.isEmpty()) return;
    const ImageLoadResult loaded = ImageIO::load(path);
    if (!loaded.ok()) {
        showToast(loaded.error, true);
        return;
    }
    const QImage img = loaded.image;
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    endEditSession();
    discardAnnotationMode();
    m_original = m_committed = m_current = img;
    m_currentPath = path;
    m_dirty = false;
    m_undo->setInitial(img);
    m_canvas->setOriginal(img);
    m_canvas->setImage(img);
    m_stageStack->setCurrentWidget(m_canvas);
    m_pendingFit = true;
    m_canvas->fitWindow();
    m_inspector->resetAll();
    m_inspector->setSelectedTab(0);
    if (auto *b = m_railGroup->button(0)) b->setChecked(true);
    m_inspector->setSourceImage(img);
    m_inspector->setDocumentSize(img.size());
    m_inspector->setEnabledEditing(true);
    setEditingEnabled(true);
    m_crumb->setText(QStringLiteral("工作台 / <b>基础调整</b>"));
    updateHeader();
    updateStatus();
    showToast(QStringLiteral("已打开 %1").arg(QFileInfo(path).fileName()));
}

void MainWindow::onUndoImageChanged(const QImage &image, const QString &label)
{
    if (m_suppressUndoImageSignal) return;
    if (image.isNull()) return;
    discardAnnotationMode();
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    endEditSession();
    m_committed = m_current = image;
    m_dirty = (m_committed != m_original);
    m_canvas->setImage(image);
    m_inspector->resetAll();
    m_inspector->setDocumentSize(image.size());
    m_inspector->setSourceImage(m_original);
    updateStatus();
    if (!label.isEmpty())
        m_statusLabel->setText(QStringLiteral("已%1 · 可继续编辑").arg(label));
}

void MainWindow::onFilterResult(int taskId, const QImage &image)
{
    if (image.isNull() || m_committed.isNull()) return;
    m_current = image;
    m_canvas->setImage(image);
    if (m_commitTaskId != 0 && taskId == m_commitTaskId) {
        m_commitTaskId = 0;
        pushUndo(m_committed, image, m_pendingCommitLabel);
        m_committed = image;
        m_dirty = (m_committed != m_original);
        m_inspector->setSourceImage(m_original); // 直方图显示原图分布
        m_statusLabel->setText(QStringLiteral("已%1 · 可继续编辑").arg(m_pendingCommitLabel));
        updateStatus();
    }
}

void MainWindow::commitImage(const QImage &after, const QString &label)
{
    if (after.isNull() || after == m_committed) return;
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    pushUndo(m_committed, after, label);
    m_committed = m_current = after;
    m_canvas->setImage(after);
    m_inspector->setSourceImage(m_original);
    m_inspector->setDocumentSize(after.size());
    m_dirty = true;
    updateStatus();
}

// ============================ 标注模式 ============================

void MainWindow::enterAnnotationMode()
{
    if (m_annotationMode || m_committed.isNull())
        return;
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    endEditSession();
    m_annotView->setImage(m_committed);
    m_annotationMode = true;
    m_stageStack->setCurrentWidget(m_annotView);
    m_annotView->setFocus(Qt::OtherFocusReason);
    m_statusLabel->setText(QStringLiteral("● 标注模式 · 选工具后在图片上绘制"));
    updateStatus();
}

void MainWindow::finishAnnotationMode()
{
    if (!m_annotationMode)
        return;
    m_annotationMode = false;
    m_annotView->commitPendingText();
    const int count = m_annotView->objects().size();
    if (count > 0) {
        const QImage merged = m_annotView->mergedImage();
        commitImage(merged, QStringLiteral("标注"));
        m_annotView->resetBase(merged);
        m_statusLabel->setText(QStringLiteral("已合并 %1 个标注 · 可随时撤销").arg(count));
    } else {
        m_annotView->resetBase(QImage());
    }
    m_stageStack->setCurrentWidget(m_canvas);
    updateStatus();
}

void MainWindow::discardAnnotationMode()
{
    if (!m_annotationMode)
        return;
    m_annotationMode = false;
    if (m_annotView)
        m_annotView->resetBase(QImage());
    if (m_stageStack)
        m_stageStack->setCurrentWidget(m_canvas);
}

void MainWindow::bakeAnnotation()
{
    if (!m_annotationMode || !m_annotView)
        return;
    m_annotView->commitPendingText();
    if (m_annotView->objects().isEmpty()) {
        showToast(QStringLiteral("没有可合并的标注"));
        return;
    }
    const int count = m_annotView->objects().size();
    const QImage merged = m_annotView->mergedImage();
    commitImage(merged, QStringLiteral("标注"));
    m_annotationMode = false;
    m_annotView->resetBase(merged);
    m_stageStack->setCurrentWidget(m_canvas);
    m_inspector->setSelectedTab(0);
    if (auto *b = m_railGroup->button(0))
        b->setChecked(true);
    m_statusLabel->setText(QStringLiteral("已合并 %1 个标注 · 可按 Ctrl+Z 撤销").arg(count));
    updateStatus();
    showToast(QStringLiteral("已合并到图像，可按 Ctrl+Z 撤销"));
    if (auto *ap = m_inspector->annotationPanel())
        ap->refresh();
}

void MainWindow::pushUndo(const QImage &before, const QImage &after, const QString &label)
{
    // QUndoStack::push 会立即调用命令 redo()，这里屏蔽其 imageChanged 信号回灌，
    // 避免把刚提交后的属性面板滑杆状态当成撤销/重做而被重置。
    m_suppressUndoImageSignal = true;
    m_undo->push(before, after, label);
    m_suppressUndoImageSignal = false;
}

void MainWindow::endEditSession()
{
    m_editSession = false;
    m_editBase = QImage();
}

void MainWindow::flushInspectorSession()
{
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    endEditSession();
    if (m_inspector) m_inspector->resetAll();
    if (!m_committed.isNull() && m_current != m_committed) {
        m_current = m_committed;
        m_canvas->setImage(m_committed);
    }
}

void MainWindow::toggleCompare(bool on)
{
    m_canvas->setComparing(on || m_spaceCompare);
    if (m_compareBtn->isChecked() != on)
        m_compareBtn->setChecked(on);
}

void MainWindow::openFileDialog()
{
    const QString startDir = m_currentPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
        : QFileInfo(m_currentPath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("打开图片"), startDir,
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.gif);;所有文件 (*)"));
    if (!path.isEmpty()) openImage(path);
}

void MainWindow::pasteImage()
{
    const QImage img = QApplication::clipboard()->image();
    if (img.isNull()) {
        showToast(QStringLiteral("剪贴板中没有图片"), true);
        return;
    }
    FilterPipeline::instance()->cancelPending();
    m_commitTaskId = 0;
    endEditSession();
    discardAnnotationMode();
    m_original = m_committed = m_current = img.convertToFormat(QImage::Format_ARGB32);
    m_currentPath.clear();
    m_dirty = true;
    m_undo->setInitial(m_original);
    m_canvas->setOriginal(m_original);
    m_canvas->setImage(m_original);
    m_stageStack->setCurrentWidget(m_canvas);
    m_pendingFit = true;
    m_canvas->fitWindow();
    m_inspector->resetAll();
    m_inspector->setSelectedTab(0);
    if (auto *b = m_railGroup->button(0)) b->setChecked(true);
    m_inspector->setSourceImage(m_original);
    m_inspector->setDocumentSize(m_original.size());
    m_inspector->setEnabledEditing(true);
    setEditingEnabled(true);
    updateHeader();
    updateStatus();
    showToast(QStringLiteral("已粘贴剪贴板图片"));
}

void MainWindow::exportImage()
{
    if (m_committed.isNull()) return;
    if (m_annotationMode) finishAnnotationMode();
    ExportDialog dlg(ImageIO::defaultExportName(m_currentPath), m_current.hasAlphaChannel(), this);
    if (dlg.exec() != QDialog::Accepted) return;
    const auto opt = dlg.options();
    QString dir = m_currentPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
        : QFileInfo(m_currentPath).absolutePath();
    QString fileName = opt.filePath;
    if (QFileInfo(fileName).isAbsolute()) {
        dir = QFileInfo(fileName).absolutePath();
        fileName = QFileInfo(fileName).fileName();
    }
    ExportConfig cfg;
    cfg.format = opt.format;
    cfg.quality = opt.quality;
    cfg.keepAlpha = opt.keepAlpha;
    const ExportResult res = ImageIO::save(m_current, dir, fileName, cfg);
    if (!res.ok) {
        showToast(res.error, true);
        return;
    }
    m_dirty = false;
    showToast(QStringLiteral("已导出到 %1").arg(QFileInfo(res.path).fileName()));
}

void MainWindow::showToast(const QString &text, bool error)
{
    m_toast->setText(text);
    m_toast->setProperty("error", error);
    m_toast->style()->unpolish(m_toast);
    m_toast->style()->polish(m_toast);
    m_toast->adjustSize();
    m_toast->move((width() - m_toast->width()) / 2, height() - 40 - m_toast->height() - 14);
    m_toast->raise();
    m_toast->show();
    m_toastTimer->start(2800);
}

void MainWindow::updateHeader()
{
    QString displayName;
    if (m_currentPath.isEmpty()) {
        displayName = m_original.isNull() ? QStringLiteral("未打开图片")
                                          : QStringLiteral("剪贴板图片");
    } else {
        displayName = QFileInfo(m_currentPath).fileName();
    }
    const QFontMetrics fm(m_fileName->font());
    const QString elided = fm.elidedText(displayName, Qt::ElideMiddle, 190);
    m_fileName->setText(elided);
    m_fileName->setToolTip(displayName);
    m_fileMeta->setText(m_original.isNull() ? QString()
        : QStringLiteral("%1 × %2").arg(m_original.width()).arg(m_original.height()));
    setWindowTitle(m_original.isNull() ? QStringLiteral("简单图像处理")
        : displayName + QStringLiteral(" — 简单图像处理"));
}

void MainWindow::updateStatus()
{
    if (m_annotationMode && m_annotView) {
        m_undoBtn->setEnabled(m_annotView->canUndo());
        m_redoBtn->setEnabled(m_annotView->canRedo());
        m_historyLabel->setText(QStringLiteral("标注 %1 / 100").arg(m_annotView->historyCount()));
        m_sizeLabel->setText(m_current.isNull() ? QStringLiteral("—")
            : QStringLiteral("%1 × %2").arg(m_current.width()).arg(m_current.height()));
        return;
    }
    m_undoBtn->setEnabled(m_undo->canUndo());
    m_redoBtn->setEnabled(m_undo->canRedo());
    m_historyLabel->setText(QStringLiteral("历史 %1 / %2").arg(m_undo->count()).arg(m_undo->maxSteps()));
    m_sizeLabel->setText(m_current.isNull() ? QStringLiteral("—")
        : QStringLiteral("%1 × %2").arg(m_current.width()).arg(m_current.height()));
    if (!FilterPipeline::instance()->isRunning() && !m_current.isNull())
        m_statusLabel->setText(m_dirty ? QStringLiteral("● 已应用编辑，可随时撤销")
                                       : QStringLiteral("● 已就绪"));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_dirty) {
        auto ret = QMessageBox::question(this, QStringLiteral("退出确认"),
            QStringLiteral("当前图片有尚未导出的编辑，确定要关闭吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    FilterPipeline::instance()->cancelPending();
    event->accept();
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (m_annotationMode) {
        QWidget::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && !m_original.isNull()) {
        m_spaceCompare = true;
        m_canvas->setComparing(true);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spaceCompare = false;
        m_canvas->setComparing(m_compareBtn->isChecked());
        event->accept();
        return;
    }
    QWidget::keyReleaseEvent(event);
}

Qt::Edges MainWindow::edgeAt(const QPoint &pos) const
{
    constexpr int m = 6;
    Qt::Edges e;
    if (pos.x() <= m) e |= Qt::LeftEdge;
    if (pos.x() >= width() - m) e |= Qt::RightEdge;
    if (pos.y() <= m) e |= Qt::TopEdge;
    if (pos.y() >= height() - m) e |= Qt::BottomEdge;
    return e;
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const Qt::Edges edges = edgeAt(event->pos());
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        // QWindow::startSystemResize 自 Qt 5.15 起提供
        if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) {
            m_resizing = true;
            event->accept();
            return;
        }
#else
        Q_UNUSED(edges)
#endif
        if (event->pos().y() < 48) {
            m_titleDragging = true;
            m_dragPos = globalPos(event) - frameGeometry().topLeft();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_resizing) return;
    if (m_titleDragging) {
        move(globalPos(event) - m_dragPos);
        event->accept();
        return;
    }
    const Qt::Edges edges = edgeAt(event->pos());
    if (edges) {
        if ((edges & (Qt::LeftEdge | Qt::RightEdge)) && (edges & (Qt::TopEdge | Qt::BottomEdge)))
            setCursor(Qt::SizeFDiagCursor);
        else if (edges & (Qt::LeftEdge | Qt::RightEdge))
            setCursor(Qt::SizeHorCursor);
        else
            setCursor(Qt::SizeVerCursor);
    } else {
        unsetCursor();
    }
    QWidget::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event)
{
    m_titleDragging = false;
    m_resizing = false;
    QWidget::mouseReleaseEvent(event);
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->pos().y() < 48) {
        isMaximized() ? showNormal() : showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_toast && m_toast->isVisible())
        m_toast->move((width() - m_toast->width()) / 2, height() - 40 - m_toast->height() - 14);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 命令行启动时画布在 show() 前尺寸尚未确定，须在首次显示后重新适应窗口
    if (m_pendingFit && m_canvas && m_canvas->hasImage()) {
        m_pendingFit = false;
        m_canvas->fitWindow();
    }
}
