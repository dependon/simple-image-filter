/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "dialogs.h"
#include "core/shortcuts.h"
#include "theme.h"
#include "cropview.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QAbstractButton>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QPushButton *chip(const QString &text, QWidget *parent, bool checkable = true)
{
    auto *b = new QPushButton(text, parent);
    b->setCheckable(checkable);
    b->setStyleSheet(QStringLiteral(
        "QPushButton { background: #272B33; color: #A6AEBC; border: 1px solid #353B46;"
        "border-radius: 14px; padding: 4px 10px; min-height: 24px; font-size: 11px; }"
        "QPushButton:checked { background: #2A3D5C; border: 1px solid #4C8DF6; color: #9DC0FF; }"));
    return b;
}

QPushButton *primary(const QString &text, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setProperty("primary", true);
    return b;
}

QDialogButtonBox *footer(QWidget *parent)
{
    auto *bb = new QDialogButtonBox(parent);
    bb->setStandardButtons(QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    return bb;
}

} // namespace

// ============================ CropDialog ============================
CropDialog::CropDialog(const QImage &image, double aspectRatio, CropShape shape, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("裁剪画面"));
    resize(1000, 620);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);

    auto *head = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("裁剪画面"), this);
    title->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600;"));
    auto *sub = new QLabel(QStringLiteral("拖动选区或八向手柄调整构图，也可直接输入像素坐标"), this);
    sub->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    head->addWidget(title);
    head->addSpacing(12);
    head->addWidget(sub);
    head->addStretch();
    root->addLayout(head);

    auto *body = new QHBoxLayout;
    body->setSpacing(18);
    m_view = new CropView(this);
    m_view->setImage(image);
    m_view->setShape(shape);
    m_view->setAspectRatio(aspectRatio);
    body->addWidget(m_view, 1);

    // 右侧参数栏
    auto *sideWrap = new QWidget(this);
    sideWrap->setFixedWidth(274);
    auto *side = new QVBoxLayout(sideWrap);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(10);
    auto sec = [side, sideWrap](const QString &t) {
        auto *l = new QLabel(t, sideWrap);
        l->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: 600; color: #A6AEBC;"));
        side->addWidget(l);
    };

    sec(QStringLiteral("裁剪比例"));
    auto *ratioGroup = new QButtonGroup(this);
    auto *r1 = chip(QStringLiteral("自由"), sideWrap);
    auto *r2 = chip(QStringLiteral("1:1"), sideWrap);
    auto *r3 = chip(QStringLiteral("4:3"), sideWrap);
    auto *r4 = chip(QStringLiteral("16:9"), sideWrap);
    auto *r5 = chip(QStringLiteral("3:4"), sideWrap);
    ratioGroup->addButton(r1, 0); ratioGroup->addButton(r2, 1);
    ratioGroup->addButton(r3, 2); ratioGroup->addButton(r4, 3);
    ratioGroup->addButton(r5, 4);
    auto *ratioRow1 = new QHBoxLayout;
    ratioRow1->addWidget(r1); ratioRow1->addWidget(r2); ratioRow1->addWidget(r3);
    auto *ratioRow2 = new QHBoxLayout;
    ratioRow2->addWidget(r4); ratioRow2->addWidget(r5); ratioRow2->addStretch();
    side->addLayout(ratioRow1);
    side->addLayout(ratioRow2);
    auto *customRow = new QHBoxLayout;
    customRow->addWidget(new QLabel(QStringLiteral("自定义"), sideWrap));
    m_customRatio = new QLineEdit(sideWrap);
    m_customRatio->setPlaceholderText(QStringLiteral("如 2:1，留空为自由"));
    customRow->addWidget(m_customRatio);
    side->addLayout(customRow);

    sec(QStringLiteral("输出形状"));
    auto *shapeCombo = new QComboBox(sideWrap);
    shapeCombo->addItem(QStringLiteral("矩形"), static_cast<int>(CropShape::Rect));
    shapeCombo->addItem(QStringLiteral("椭圆 / 正圆"), static_cast<int>(CropShape::Ellipse));
    shapeCombo->setCurrentIndex(static_cast<int>(shape));
    side->addWidget(shapeCombo);

    sec(QStringLiteral("选区坐标（像素）"));
    auto *coordGrid = new QGridLayout;
    coordGrid->setHorizontalSpacing(8);
    coordGrid->setVerticalSpacing(8);
    auto makeSpin = [this, sideWrap, &coordGrid](const QString &name, int row, int col, int maxv) {
        coordGrid->addWidget(new QLabel(name, sideWrap), row, col);
        auto *sb = new QSpinBox(sideWrap);
        sb->setRange(0, maxv);
        sb->setSuffix(QStringLiteral(" px"));
        coordGrid->addWidget(sb, row, col + 1);
        return sb;
    };
    m_x = makeSpin(QStringLiteral("X"), 0, 0, std::max(1, image.width())); m_x->setObjectName(QStringLiteral("cropX"));
    m_y = makeSpin(QStringLiteral("Y"), 0, 2, std::max(1, image.height())); m_y->setObjectName(QStringLiteral("cropY"));
    m_w = makeSpin(QStringLiteral("宽"), 1, 0, std::max(1, image.width())); m_w->setObjectName(QStringLiteral("cropW"));
    m_h = makeSpin(QStringLiteral("高"), 1, 2, std::max(1, image.height())); m_h->setObjectName(QStringLiteral("cropH"));
    side->addLayout(coordGrid);

    auto *maskRow = new QHBoxLayout;
    maskRow->addWidget(new QLabel(QStringLiteral("遮罩浓度"), sideWrap));
    auto *maskSlider = new QSlider(Qt::Horizontal, sideWrap);
    maskSlider->setRange(0, 95);
    maskSlider->setValue(60);
    maskRow->addWidget(maskSlider);
    side->addLayout(maskRow);

    sec(QStringLiteral("实时预览"));
    m_preview = new QLabel(sideWrap);
    m_preview->setFixedSize(120, 90);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setStyleSheet(QStringLiteral("background: #131519; border: 1px solid #353B46; border-radius: 6px;"));
    side->addWidget(m_preview);
    m_outputInfo = new QLabel(sideWrap);
    m_outputInfo->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    side->addWidget(m_outputInfo);
    side->addStretch();

    auto *resetBtn = new QPushButton(QStringLiteral("重置选区"), sideWrap);
    side->addWidget(resetBtn);
    body->addWidget(sideWrap);
    root->addLayout(body);

    auto *bb = footer(this);
    auto *apply = primary(QStringLiteral("应用到画布"), this);
    bb->addButton(apply, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);

    auto updatePreview = [this, shapeCombo] {
        if (m_updating) return;
        const CropRect r = m_view->normalizedSelection();
        const QImage cropped = m_view->croppedImage();
        m_preview->setPixmap(QPixmap::fromImage(cropped).scaled(
            112, 82, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        m_outputInfo->setText(QStringLiteral("输出 %1 × %2 px · %3")
                              .arg(r.width).arg(r.height)
                              .arg(shapeCombo->currentIndex() == 0 ? QStringLiteral("矩形")
                                                                   : QStringLiteral("椭圆")));
    };
    auto refresh = [this, updatePreview] {
        updatePreview();
        syncSpinBoxes(m_view->selection());
    };
    connect(m_view, &CropView::selectionChanged, this, [this, refresh](const CropRect &) {
        m_updating = true;
        refresh();
        m_updating = false;
    });
    connect(maskSlider, &QSlider::valueChanged, m_view, &CropView::setMaskOpacity);
    connect(maskSlider, &QSlider::valueChanged, this, updatePreview);
    connect(shapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, updatePreview](int idx) {
        m_view->setShape(idx == 0 ? CropShape::Rect : CropShape::Ellipse);
        updatePreview();
    });
    connect(ratioGroup, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, [this, ratioGroup, refresh](QAbstractButton *btn) {
        static const double vals[] = {0.0, 1.0, 4.0 / 3.0, 16.0 / 9.0, 0.75};
        const int id = ratioGroup->id(btn);
        m_customRatio->clear();
        m_view->setAspectRatio(vals[id]);
        refresh();
    });
    connect(m_customRatio, &QLineEdit::editingFinished, this, [this, ratioGroup, refresh] {
        const double r = CropGeometry::parseRatio(m_customRatio->text());
        if (r > 0.0) {
            ratioGroup->setExclusive(false);
            for (QAbstractButton *b : ratioGroup->buttons()) b->setChecked(false);
            ratioGroup->setExclusive(true);
            m_view->setAspectRatio(r);
            refresh();
        } else if (m_customRatio->text().trimmed().isEmpty()) {
            m_view->setAspectRatio(0.0);
            refresh();
        }
    });
    connect(m_x, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { if (!m_updating) applySpinBoxes(); });
    connect(m_y, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { if (!m_updating) applySpinBoxes(); });
    connect(m_w, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { if (!m_updating) applySpinBoxes(); });
    connect(m_h, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { if (!m_updating) applySpinBoxes(); });
    connect(resetBtn, &QPushButton::clicked, this, [this, ratioGroup, maskSlider] {
        m_customRatio->clear();
        if (auto *b = ratioGroup->button(0)) b->setChecked(true);
        m_view->setAspectRatio(0.0);
        m_view->resetSelection();
        maskSlider->setValue(60);
    });
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    const int preset = aspectRatio > 0.01
        ? (std::abs(aspectRatio - 1.0) < 0.02 ? 1
           : (std::abs(aspectRatio - 4.0 / 3.0) < 0.02 ? 2
              : (std::abs(aspectRatio - 16.0 / 9.0) < 0.02 ? 3
                 : (std::abs(aspectRatio - 0.75) < 0.02 ? 4 : 0))))
        : 0;
    if (!image.isNull() && aspectRatio > 0.01)
        m_customRatio->setText(CropGeometry::formatRatio(aspectRatio));
    if (auto *b = ratioGroup->button(preset)) b->setChecked(true);
    refresh();
}

void CropDialog::syncSpinBoxes(const CropRect &rect)
{
    m_updating = true;
    m_x->setValue(rect.x);
    m_y->setValue(rect.y);
    m_w->setValue(rect.width);
    m_h->setValue(rect.height);
    m_updating = false;
}

void CropDialog::applySpinBoxes()
{
    m_updating = true;
    m_view->setSelection(CropRect{m_x->value(), m_y->value(), m_w->value(), m_h->value()});
    m_updating = false;
    syncSpinBoxes(m_view->selection());
    const CropRect r = m_view->normalizedSelection();
    m_preview->setPixmap(QPixmap::fromImage(m_view->croppedImage()).scaled(
        112, 82, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_outputInfo->setText(QStringLiteral("输出 %1 × %2 px").arg(r.width).arg(r.height));
}

QImage CropDialog::croppedImage() const
{
    return m_view ? m_view->croppedImage() : QImage();
}

CropRect CropDialog::selection() const
{
    return m_view ? m_view->normalizedSelection() : CropRect();
}

// ============================ ResizeDialog ============================
ResizeDialog::ResizeDialog(const QSize &original, QWidget *parent)
    : QDialog(parent), m_ratio(original.height() > 0
        ? static_cast<double>(original.width()) / original.height() : 1.0)
{
    setWindowTitle(QStringLiteral("调整图像尺寸"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(14);
    auto *title = new QLabel(QStringLiteral("调整图像尺寸"), this);
    title->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600;"));
    root->addWidget(title);

    auto *form = new QFormLayout;
    form->setSpacing(12);
    m_lock = new QCheckBox(QStringLiteral("锁定宽高比"), this);
    m_lock->setChecked(true);
    m_lock->setText(QStringLiteral("锁定宽高比  %1 : 1").arg(QString::number(m_ratio, 'f', 2)));
    form->addRow(QString(), m_lock);

    m_width = new QSpinBox(this);
    m_width->setRange(1, 10000);
    m_width->setValue(original.width());
    m_width->setSuffix(QStringLiteral(" px"));
    m_height = new QSpinBox(this);
    m_height->setRange(1, 10000);
    m_height->setValue(original.height());
    m_height->setSuffix(QStringLiteral(" px"));
    form->addRow(QStringLiteral("宽度"), m_width);
    form->addRow(QStringLiteral("高度"), m_height);

    m_interp = new QComboBox(this);
    m_interp->addItem(QStringLiteral("高质量平滑插值"), 1);
    m_interp->addItem(QStringLiteral("快速插值"), 0);
    form->addRow(QStringLiteral("插值方式"), m_interp);
    root->addLayout(form);

    auto *info = new QLabel(QStringLiteral("原尺寸 %1 × %2").arg(original.width()).arg(original.height()), this);
    info->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    root->addWidget(info);

    auto onWidth = [this](int w) {
        if (m_updating) return;
        m_updating = true;
        if (m_lock->isChecked())
            m_height->setValue(std::max(1, qRound(w / m_ratio)));
        m_updating = false;
    };
    auto onHeight = [this](int h) {
        if (m_updating) return;
        m_updating = true;
        if (m_lock->isChecked())
            m_width->setValue(std::max(1, qRound(h * m_ratio)));
        m_updating = false;
    };
    connect(m_width, QOverload<int>::of(&QSpinBox::valueChanged), this, onWidth);
    connect(m_height, QOverload<int>::of(&QSpinBox::valueChanged), this, onHeight);

    auto *bb = footer(this);
    auto *ok = primary(QStringLiteral("调整尺寸"), this);
    bb->addButton(ok, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

ResizeOptions ResizeDialog::options() const
{
    return {QSize(m_width->value(), m_height->value()), m_interp->currentData().toBool()};
}

// ============================ ExportDialog ============================
ExportDialog::ExportDialog(const QString &defaultName, bool sourceHasAlpha, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("导出图片"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(14);
    auto *title = new QLabel(QStringLiteral("导出图片"), this);
    title->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600;"));
    root->addWidget(title);

    auto *form = new QFormLayout;
    form->setSpacing(12);
    m_format = new QComboBox(this);
    m_format->addItem(QStringLiteral("PNG（无损，支持透明）"), QStringLiteral("PNG"));
    m_format->addItem(QStringLiteral("JPG（体积小，不支持透明）"), QStringLiteral("JPG"));
    m_format->addItem(QStringLiteral("WebP（支持透明）"), QStringLiteral("WebP"));
    form->addRow(QStringLiteral("格式"), m_format);

    m_qualityLabel = new QLabel(QStringLiteral("90%"), this);
    m_quality = new QSlider(Qt::Horizontal, this);
    m_quality->setRange(10, 100);
    m_quality->setValue(90);
    auto *qRow = new QHBoxLayout;
    qRow->addWidget(m_quality);
    qRow->addWidget(m_qualityLabel);
    form->addRow(QStringLiteral("质量"), qRow);
    connect(m_quality, &QSlider::valueChanged, this, [this](int v) {
        m_qualityLabel->setText(QStringLiteral("%1%").arg(v));
    });

    m_name = new QLineEdit(defaultName, this);
    form->addRow(QStringLiteral("文件名"), m_name);
    m_alpha = new QCheckBox(QStringLiteral("保留透明通道（PNG / WebP）"), this);
    m_alpha->setChecked(sourceHasAlpha);
    form->addRow(QString(), m_alpha);
    root->addLayout(form);

    auto *bb = footer(this);
    auto *ok = primary(QStringLiteral("保存导出"), this);
    bb->addButton(ok, QDialogButtonBox::AcceptRole);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

ExportOptions ExportDialog::options() const
{
    return {m_format->currentData().toString(), m_name->text().trimmed(),
            m_quality->value(), m_alpha->isChecked()};
}

// ============================ HelpDialog ============================
HelpDialog::HelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("快捷键与帮助"));
    resize(560, 420);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(10);
    auto *title = new QLabel(QStringLiteral("快捷键与帮助"), this);
    title->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600;"));
    auto *sub = new QLabel(QStringLiteral("按 F1 打开本窗口 · 按 Esc 关闭"), this);
    sub->setStyleSheet(QStringLiteral("color: #717A89; font-size: 11px;"));
    root->addWidget(title);
    root->addWidget(sub);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(8);
    int row = 0;
    QString lastGroup;
    for (const auto &e : Shortcuts::all()) {
        if (e.group != lastGroup) {
            auto *g = new QLabel(e.group, this);
            g->setStyleSheet(QStringLiteral("color: #4C8DF6; font-size: 12px; font-weight: 600; padding-top: 6px;"));
            grid->addWidget(g, row++, 0, 1, 2);
            lastGroup = e.group;
        }
        auto *name = new QLabel(e.name, this);
        auto *key = new QLabel(e.key, this);
        key->setAlignment(Qt::AlignRight);
        key->setStyleSheet(QStringLiteral("color: #EEF0F4; background: #272B33; border: 1px solid #353B46;"
                                         "border-radius: 4px; padding: 2px 9px; font-size: 11px;"));
        grid->addWidget(name, row, 0);
        grid->addWidget(key, row, 1);
        ++row;
    }
    root->addLayout(grid);
    root->addStretch();
    auto *ok = primary(QStringLiteral("知道了"), this);
    ok->setFixedWidth(96);
    auto *btnRow = new QHBoxLayout;
    btnRow->addStretch();
    btnRow->addWidget(ok);
    root->addLayout(btnRow);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
}

void HelpDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        reject();
        return;
    }
    QDialog::keyPressEvent(event);
}
