/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "localdialogs.h"
#include "core/docaligner.h"
#include "core/filterpipeline.h"
#include "core/migan.h"

#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>

namespace {

QPushButton *chip(const QString &text, QWidget *parent, bool checkable = true)
{
    auto *b = new QPushButton(text, parent);
    b->setCheckable(checkable);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QStringLiteral(
        "QPushButton { background: #272B33; color: #A6AEBC; border: 1px solid #353B46;"
        "border-radius: 14px; padding: 4px 10px; min-height: 24px; font-size: 11px; }"
        "QPushButton:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"
        "QPushButton:disabled { color: #4A505C; border-color: #2A2F38; }"));
    return b;
}

QPushButton *primaryButton(const QString &text, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setProperty("primary", true);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QDialogButtonBox *footer(QWidget *parent)
{
    auto *bb = new QDialogButtonBox(parent);
    // 用自定义按钮，避免系统语言/翻译导致标准按钮文字显示为 “Cancel”
    auto *cancel = bb->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    cancel->setAutoDefault(false);
    return bb;
}

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: 600; color: #A6AEBC;"));
    return l;
}

QLabel *dimLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px; line-height: 1.6;"));
    return l;
}

void buildHeader(QVBoxLayout *root, QWidget *parent, const QString &title, const QString &subtitle)
{
    auto *head = new QHBoxLayout;
    auto *titleLabel = new QLabel(title, parent);
    titleLabel->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600;"));
    auto *subLabel = new QLabel(subtitle, parent);
    subLabel->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    head->addWidget(titleLabel);
    head->addSpacing(12);
    head->addWidget(subLabel);
    head->addStretch();
    root->addLayout(head);
}

} // namespace

// ============================ LocalAdjustDialog ============================

LocalAdjustDialog::LocalAdjustDialog(const QImage &image, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("局部调整"));
    resize(1060, 660);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);
    buildHeader(root, this, QStringLiteral("局部调整"),
                QStringLiteral("用画笔、线性渐变或径向蒙版限定范围，只改变选区内的画面"));

    auto *body = new QHBoxLayout;
    body->setSpacing(18);
    m_view = new LocalAdjustView(this);
    m_view->setImage(image);
    body->addWidget(m_view, 1);

    auto *sideWrap = new QWidget(this);
    sideWrap->setFixedWidth(282);
    auto *side = new QVBoxLayout(sideWrap);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(8);

    // 蒙版方式
    side->addWidget(sectionLabel(QStringLiteral("蒙版方式"), sideWrap));
    auto *toolGroup = new QButtonGroup(this);
    auto *toolBrush = chip(QStringLiteral("画笔"), sideWrap);
    auto *toolLinear = chip(QStringLiteral("线性渐变"), sideWrap);
    auto *toolRadial = chip(QStringLiteral("径向渐变"), sideWrap);
    toolBrush->setObjectName(QStringLiteral("localToolBrush"));
    toolLinear->setObjectName(QStringLiteral("localToolLinear"));
    toolRadial->setObjectName(QStringLiteral("localToolRadial"));
    toolBrush->setChecked(true);
    toolGroup->addButton(toolBrush, static_cast<int>(LocalMaskTool::Brush));
    toolGroup->addButton(toolLinear, static_cast<int>(LocalMaskTool::Linear));
    toolGroup->addButton(toolRadial, static_cast<int>(LocalMaskTool::Radial));
    auto *toolRow = new QHBoxLayout;
    toolRow->setSpacing(6);
    toolRow->addWidget(toolBrush);
    toolRow->addWidget(toolLinear);
    toolRow->addWidget(toolRadial);
    toolRow->addStretch();
    side->addLayout(toolRow);
    m_toolHint = dimLabel(QString(), sideWrap);
    side->addWidget(m_toolHint);

    // 画笔参数
    m_brushBox = new QWidget(sideWrap);
    auto *brushLay = new QVBoxLayout(m_brushBox);
    brushLay->setContentsMargins(0, 0, 0, 0);
    brushLay->setSpacing(6);
    auto *sizeRow = new QHBoxLayout;
    sizeRow->addWidget(new QLabel(QStringLiteral("画笔大小"), m_brushBox));
    auto *sizeSlider = new QSlider(Qt::Horizontal, m_brushBox);
    sizeSlider->setObjectName(QStringLiteral("localBrushSize"));
    sizeSlider->setRange(8, 200);
    sizeSlider->setValue(56);
    auto *sizeValue = new QLabel(QStringLiteral("56 px"), m_brushBox);
    sizeValue->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
    sizeValue->setFixedWidth(44);
    sizeValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    sizeRow->addWidget(sizeSlider, 1);
    sizeRow->addWidget(sizeValue);
    brushLay->addLayout(sizeRow);
    auto *eraseRow = new QHBoxLayout;
    auto *eraseChip = chip(QStringLiteral("橡皮擦"), m_brushBox);
    eraseChip->setObjectName(QStringLiteral("localEraser"));
    eraseRow->addWidget(eraseChip);
    eraseRow->addStretch();
    brushLay->addLayout(eraseRow);
    side->addWidget(m_brushBox);

    // 羽化 / 反转 / 清除
    auto *featherRow = new QHBoxLayout;
    auto *featherLabel = new QLabel(QStringLiteral("边缘羽化"), sideWrap);
    auto *featherSlider = new QSlider(Qt::Horizontal, sideWrap);
    featherSlider->setObjectName(QStringLiteral("localFeather"));
    featherSlider->setRange(0, 100);
    featherSlider->setValue(55);
    auto *featherValue = new QLabel(QStringLiteral("55"), sideWrap);
    featherValue->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
    featherValue->setFixedWidth(26);
    featherValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    featherRow->addWidget(featherLabel);
    featherRow->addWidget(featherSlider, 1);
    featherRow->addWidget(featherValue);
    side->addLayout(featherRow);

    auto *maskToolsRow = new QHBoxLayout;
    auto *invertChip = chip(QStringLiteral("反转蒙版"), sideWrap);
    invertChip->setObjectName(QStringLiteral("localInvert"));
    auto *clearBtn = new QPushButton(QStringLiteral("清除蒙版"), sideWrap);
    clearBtn->setObjectName(QStringLiteral("localClearMask"));
    clearBtn->setCursor(Qt::PointingHandCursor);
    maskToolsRow->addWidget(invertChip);
    maskToolsRow->addWidget(clearBtn);
    maskToolsRow->addStretch();
    side->addLayout(maskToolsRow);

    // 局部效果
    side->addSpacing(4);
    side->addWidget(sectionLabel(QStringLiteral("局部效果"), sideWrap));
    m_effect = new QComboBox(sideWrap);
    m_effect->setObjectName(QStringLiteral("localEffect"));
    for (LocalEdit::LocalEffect fx : LocalEdit::effects())
        m_effect->addItem(LocalEdit::effectName(fx), static_cast<int>(fx));
    side->addWidget(m_effect);

    auto *strengthRow = new QHBoxLayout;
    auto *strengthLabel = new QLabel(QStringLiteral("效果强度"), sideWrap);
    m_strength = new QSlider(Qt::Horizontal, sideWrap);
    m_strength->setObjectName(QStringLiteral("localStrength"));
    m_strength->setRange(0, 100);
    m_strength->setValue(60);
    m_strengthLabel = new QLabel(QStringLiteral("60%"), sideWrap);
    m_strengthLabel->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
    m_strengthLabel->setFixedWidth(34);
    m_strengthLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    strengthRow->addWidget(strengthLabel);
    strengthRow->addWidget(m_strength, 1);
    strengthRow->addWidget(m_strengthLabel);
    side->addLayout(strengthRow);

    auto *note = dimLabel(QStringLiteral("蓝色半透明区域就是蒙版生效范围；可切换工具重新绘制，也可随时开启/关闭反转。"), sideWrap);
    side->addWidget(note);
    side->addStretch();

    auto *resetBtn = new QPushButton(QStringLiteral("重置当前工具"), sideWrap);
    resetBtn->setObjectName(QStringLiteral("localResetTool"));
    resetBtn->setCursor(Qt::PointingHandCursor);
    side->addWidget(resetBtn);
    body->addWidget(sideWrap);
    root->addLayout(body);

    auto *bb = footer(this);
    auto *apply = primaryButton(QStringLiteral("应用局部调整"), this);
    apply->setObjectName(QStringLiteral("localApplyButton"));
    bb->addButton(apply, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);

    m_view->setEffect(LocalEdit::LocalEffect::Blur);
    m_view->setStrength(60);
    m_view->setBrushSize(56);
    m_view->setBrushFeather(55);
    m_toolHint->setText(QStringLiteral("在画面上涂抹需要调整的区域；开启橡皮擦可擦掉画多的部分。"));

    connect(toolGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this,
            [this, toolGroup](QAbstractButton *btn) {
        const int id = toolGroup->id(btn);
        m_view->setTool(static_cast<LocalMaskTool>(id));
        m_brushBox->setEnabled(id == static_cast<int>(LocalMaskTool::Brush));
        switch (id) {
        case 0: m_toolHint->setText(QStringLiteral("在画面上涂抹需要调整的区域；开启橡皮擦可擦掉画多的部分。")); break;
        case 1: m_toolHint->setText(QStringLiteral("在画面上从起点拖到终点，渐变方向与拖拽方向一致。")); break;
        default: m_toolHint->setText(QStringLiteral("在画面上拖拽框选椭圆区域，中心完全生效、边缘羽化过渡。")); break;
        }
    });
    connect(sizeSlider, &QSlider::valueChanged, this, [this, sizeValue](int v) {
        sizeValue->setText(QStringLiteral("%1 px").arg(v));
        m_view->setBrushSize(v);
    });
    connect(featherSlider, &QSlider::valueChanged, this, [this, featherValue](int v) {
        featherValue->setText(QString::number(v));
        m_view->setBrushFeather(v);
    });
    connect(eraseChip, &QPushButton::toggled, m_view, &LocalAdjustView::setBrushErase);
    connect(invertChip, &QPushButton::toggled, m_view, &LocalAdjustView::setInvert);
    connect(clearBtn, &QPushButton::clicked, m_view, &LocalAdjustView::clearMask);
    connect(resetBtn, &QPushButton::clicked, m_view, &LocalAdjustView::clearMask);
    connect(m_effect, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        m_view->setEffect(effect());
    });
    connect(m_strength, &QSlider::valueChanged, this, [this](int v) {
        m_strengthLabel->setText(QStringLiteral("%1%").arg(v));
        m_view->setStrength(v);
    });
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

LocalEdit::LocalEffect LocalAdjustDialog::effect() const
{
    return static_cast<LocalEdit::LocalEffect>(m_effect ? m_effect->currentData().toInt() : 0);
}

int LocalAdjustDialog::strength() const
{
    return m_strength ? m_strength->value() : 0;
}

QImage LocalAdjustDialog::applyTo(const QImage &base) const
{
    if (base.isNull() || !m_view || !m_view->hasMaskContent() || strength() <= 0)
        return base;
    const QImage mask = m_view->maskForSize(base.size());
    if (mask.isNull())
        return base;
    return LocalEdit::applyLocal(base, mask, effect(), strength());
}

// ============================ RepairDialog ============================

RepairDialog::RepairDialog(const QImage &image, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("消除修复"));
    resize(1060, 660);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);
    buildHeader(root, this, QStringLiteral("消除修复"),
                QStringLiteral("涂抹不想要的物体、水印或污点，自动从周围内容修复"));

    auto *body = new QHBoxLayout;
    body->setSpacing(18);
    m_view = new RepairView(this);
    m_view->setImage(image);
    body->addWidget(m_view, 1);

    auto *sideWrap = new QWidget(this);
    sideWrap->setFixedWidth(282);
    auto *side = new QVBoxLayout(sideWrap);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(10);

    side->addWidget(sectionLabel(QStringLiteral("修复方式"), sideWrap));
    m_mode = new QComboBox(sideWrap);
    m_mode->setObjectName(QStringLiteral("repairMode"));
    m_mode->addItem(QStringLiteral("污点修复（平滑扩散 · 适合小污点）"),
                    static_cast<int>(LocalEdit::RepairMode::Heal));
    m_mode->addItem(QStringLiteral("内容识别消除（纹理复制 · 适合物体/水印）"),
                    static_cast<int>(LocalEdit::RepairMode::ContentAware));
    m_mode->addItem(QStringLiteral("AI 智能消除（MI-GAN 本地模型 · 适合去物体/路人）"),
                    static_cast<int>(LocalEdit::RepairMode::AiInpaint));
    m_mode->setCurrentIndex(2);
    side->addWidget(m_mode);
    m_modeHint = dimLabel(QString(), sideWrap);
    side->addWidget(m_modeHint);

    auto *sizeRow = new QHBoxLayout;
    sizeRow->addWidget(new QLabel(QStringLiteral("画笔大小"), sideWrap));
    auto *sizeSlider = new QSlider(Qt::Horizontal, sideWrap);
    sizeSlider->setObjectName(QStringLiteral("repairBrushSize"));
    sizeSlider->setRange(8, 200);
    sizeSlider->setValue(48);
    auto *sizeValue = new QLabel(QStringLiteral("48 px"), sideWrap);
    sizeValue->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
    sizeValue->setFixedWidth(44);
    sizeValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    sizeRow->addWidget(sizeSlider, 1);
    sizeRow->addWidget(sizeValue);
    side->addLayout(sizeRow);

    auto *clearBtn = new QPushButton(QStringLiteral("清除涂抹"), sideWrap);
    clearBtn->setObjectName(QStringLiteral("repairClear"));
    clearBtn->setCursor(Qt::PointingHandCursor);
    side->addWidget(clearBtn);

    auto *note = dimLabel(QStringLiteral("红色区域会被修复。AI 智能消除使用内置 MI-GAN 512 模型在本地生成周围内容，适合物体、路人、纯色背景；大图按 512×512 分块推理，可随时取消。"), sideWrap);
    side->addWidget(note);
    side->addStretch();
    body->addWidget(sideWrap);
    root->addLayout(body);

    auto *bb = footer(this);
    auto *apply = primaryButton(QStringLiteral("开始修复"), this);
    apply->setObjectName(QStringLiteral("repairApplyButton"));
    bb->addButton(apply, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);

    auto updateModeHint = [this]() {
        switch (mode()) {
        case LocalEdit::RepairMode::Heal:
            m_modeHint->setText(QStringLiteral("平滑扩散：用周围像素渐变填充，适合痘印、灰尘、小划痕等小面积修补。"));
            break;
        case LocalEdit::RepairMode::ContentAware:
            m_modeHint->setText(QStringLiteral("内容识别：从周围寻找相似纹理复制填充，适合去物体、去水印、去路人；面积越小越自然。"));
            break;
        case LocalEdit::RepairMode::AiInpaint:
            m_modeHint->setText(QStringLiteral("AI 智能消除：本地 MI-GAN 模型重建涂抹区域，适合较大物体、路人与纯色背景；512×512 分块推理，耗时数秒/块。"));
            break;
        }
    };
    updateModeHint();

    connect(sizeSlider, &QSlider::valueChanged, this, [this, sizeValue](int v) {
        sizeValue->setText(QStringLiteral("%1 px").arg(v));
        m_view->setBrushSize(v);
    });
    connect(clearBtn, &QPushButton::clicked, m_view, &RepairView::clearMask);
    connect(m_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [updateModeHint](int) { updateModeHint(); });
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

LocalEdit::RepairMode RepairDialog::mode() const
{
    return static_cast<LocalEdit::RepairMode>(m_mode ? m_mode->currentData().toInt()
                                                     : static_cast<int>(LocalEdit::RepairMode::ContentAware));
}

QImage RepairDialog::applyTo(const QImage &base) const
{
    return applyTo(base, std::function<bool(int, int)>());
}

QImage RepairDialog::applyTo(const QImage &base,
                             const std::function<bool(int, int)> &progress) const
{
    m_aiError.clear();
    if (base.isNull() || !m_view || !m_view->hasMaskContent())
        return base;
    const QImage mask = m_view->maskForSize(base.size());
    if (mask.isNull())
        return base;
    if (mode() == LocalEdit::RepairMode::AiInpaint) {
        const MiganResult res = MiganInpaint::instance().inpaint(base, mask, MiganOptions(), progress);
        if (!res.ok && !res.cancelled)
            m_aiError = res.error;
        return res.ok ? res.image : base;
    }
    return LocalEdit::repair(base, mask, mode());
}

// ============================ PerspectiveDialog ============================

PerspectiveDialog::PerspectiveDialog(const QImage &image, QWidget *parent)
    : QDialog(parent)
    , m_image(image)
{
    setWindowTitle(QStringLiteral("文档透视校正"));
    resize(1060, 660);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);
    buildHeader(root, this, QStringLiteral("文档透视校正"),
                QStringLiteral("拖动四个角对齐纸张边缘，把斜拍的文档拉正为矩形"));

    auto *body = new QHBoxLayout;
    body->setSpacing(18);
    m_view = new PerspectiveView(this);
    m_view->setImage(image);
    body->addWidget(m_view, 1);

    auto *sideWrap = new QWidget(this);
    sideWrap->setFixedWidth(282);
    auto *side = new QVBoxLayout(sideWrap);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(10);

    side->addWidget(sectionLabel(QStringLiteral("输出信息"), sideWrap));
    m_outputInfo = new QLabel(sideWrap);
    m_outputInfo->setObjectName(QStringLiteral("perspectiveOutputInfo"));
    m_outputInfo->setStyleSheet(QStringLiteral("color: #EEF0F4; font-size: 12px;"));
    side->addWidget(m_outputInfo);

    side->addSpacing(4);
    side->addWidget(sectionLabel(QStringLiteral("套用扫描增强"), sideWrap));
    m_scanMode = new QComboBox(sideWrap);
    m_scanMode->setObjectName(QStringLiteral("perspectiveScanMode"));
    m_scanMode->addItem(QStringLiteral("不套用（仅校正透视）"), 0);
    m_scanMode->addItem(QStringLiteral("扫描件·增强（彩色白底，保留印章/照片）"), 1);
    m_scanMode->addItem(QStringLiteral("扫描件·黑白（二值化，文字最清晰）"), 2);
    side->addWidget(m_scanMode);

    auto *note = dimLabel(QStringLiteral("四个角按 左上 → 右上 → 右下 → 左下 的顺序连接；拖到纸张四个角后，外侧多余背景会被裁掉并按平均边长输出新尺寸。套用扫描增强后可直接得到类似扫描仪的文档效果。"), sideWrap);
    side->addWidget(note);

    side->addSpacing(4);
    m_autoDetect = new QPushButton(QStringLiteral("自动检测边框"), sideWrap);
    m_autoDetect->setObjectName(QStringLiteral("perspectiveAutoDetect"));
    m_autoDetect->setCursor(Qt::PointingHandCursor);
    m_autoDetect->setToolTip(QStringLiteral("调用内置 DocAligner 模型识别纸张四角并预填，识别后仍可手动拖动微调"));
    side->addWidget(m_autoDetect);
    m_detectStatus = dimLabel(QStringLiteral("点击按钮自动识别文档四角；识别失败时可手动拖动四角。"), sideWrap);
    m_detectStatus->setObjectName(QStringLiteral("perspectiveDetectStatus"));
    side->addWidget(m_detectStatus);
    side->addStretch();

    auto *resetBtn = new QPushButton(QStringLiteral("重置四角"), sideWrap);
    resetBtn->setObjectName(QStringLiteral("perspectiveReset"));
    resetBtn->setCursor(Qt::PointingHandCursor);
    side->addWidget(resetBtn);
    body->addWidget(sideWrap);
    root->addLayout(body);

    auto *bb = footer(this);
    auto *apply = primaryButton(QStringLiteral("应用透视校正"), this);
    apply->setObjectName(QStringLiteral("perspectiveApplyButton"));
    bb->addButton(apply, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);

    connect(m_view, &PerspectiveView::quadChanged, this, [this] {
        updateOutputInfo();
    });
    connect(resetBtn, &QPushButton::clicked, m_view, &PerspectiveView::resetQuad);
    connect(m_autoDetect, &QPushButton::clicked, this, &PerspectiveDialog::autoDetectBorder);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateOutputInfo();
}

void PerspectiveDialog::updateOutputInfo()
{
    if (!m_outputInfo || !m_view)
        return;
    const QSize out = m_view->outputSize();
    if (out.isEmpty())
        m_outputInfo->setText(QStringLiteral("输出尺寸：—"));
    else
        m_outputInfo->setText(QStringLiteral("输出尺寸：%1 × %2 px").arg(out.width()).arg(out.height()));
}

void PerspectiveDialog::autoDetectBorder()
{
    if (!m_autoDetect || !m_view || m_image.isNull())
        return;
    m_autoDetect->setEnabled(false);
    if (m_detectStatus) {
        m_detectStatus->setStyleSheet(QStringLiteral("color: #A6AEBC; font-size: 11px;"));
        m_detectStatus->setText(QStringLiteral("正在检测文档边框…"));
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const DocQuadResult res = DocAligner::instance().detect(m_image);
    QApplication::restoreOverrideCursor();
    m_autoDetect->setEnabled(true);

    if (res.valid) {
        m_view->setQuad(res.quad);
        if (m_detectStatus) {
            m_detectStatus->setStyleSheet(QStringLiteral("color: #7ED6A0; font-size: 11px;"));
            m_detectStatus->setText(QStringLiteral("已自动检测文档边框（置信度 %1%），可继续拖动四角微调").arg(qRound(res.confidence * 100)));
        }
    } else {
        if (m_detectStatus) {
            m_detectStatus->setStyleSheet(QStringLiteral("color: #E2A85C; font-size: 11px;"));
            m_detectStatus->setText(QStringLiteral("未检测到完整文档边框（%1），请手动拖动四角").arg(res.error));
        }
    }
    updateOutputInfo();
}

int PerspectiveDialog::scanMode() const
{
    return m_scanMode ? m_scanMode->currentData().toInt() : 0;
}

QString PerspectiveDialog::outputInfoText() const
{
    return m_outputInfo ? m_outputInfo->text() : QString();
}

QImage PerspectiveDialog::applyTo(const QImage &base) const
{
    if (base.isNull() || !m_view)
        return base;
    const QPolygonF quad = m_view->quad();
    const QSize outSize = LocalEdit::perspectiveOutputSize(base.size(), quad);
    if (outSize.isEmpty())
        return base;
    QImage warped = LocalEdit::perspectiveWarp(base, quad, outSize);
    if (warped.isNull())
        return base;
    const int mode = scanMode();
    if (mode == 1 || mode == 2) {
        FilterSpec spec;
        spec.kind = mode == 1 ? FilterKind::DocScan : FilterKind::DocScanBW;
        spec.strength = 100;
        warped = FilterPipeline::applySync(warped, spec);
    }
    return warped;
}
