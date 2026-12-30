/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 统一对话框组：裁剪画面 / 调整尺寸 / 导出图片 / 快捷键帮助。
 */
#ifndef UI_DIALOGS_H
#define UI_DIALOGS_H

#include "core/cropgeometry.h"

#include <QDialog>
#include <QImage>
#include <QSize>
#include <QString>

class CropView;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;

class CropDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CropDialog(const QImage &image, double aspectRatio = 0.0,
                        CropShape shape = CropShape::Rect, QWidget *parent = nullptr);
    QImage croppedImage() const;
    CropRect selection() const;

private:
    void syncSpinBoxes(const CropRect &rect);
    void applySpinBoxes();

    CropView *m_view = nullptr;
    QSpinBox *m_x = nullptr;
    QSpinBox *m_y = nullptr;
    QSpinBox *m_w = nullptr;
    QSpinBox *m_h = nullptr;
    QLineEdit *m_customRatio = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_outputInfo = nullptr;
    bool m_updating = false;
};

struct ResizeOptions {
    QSize size;
    bool smooth = true;
};

class ResizeDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ResizeDialog(const QSize &original, QWidget *parent = nullptr);
    ResizeOptions options() const;

private:
    QSpinBox *m_width = nullptr;
    QSpinBox *m_height = nullptr;
    QCheckBox *m_lock = nullptr;
    QComboBox *m_interp = nullptr;
    double m_ratio = 1.0;
    bool m_updating = false;
};

struct ExportOptions {
    QString format = QStringLiteral("PNG");
    QString filePath;
    int quality = 90;
    bool keepAlpha = true;
};

class ExportDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ExportDialog(const QString &defaultName, bool sourceHasAlpha, QWidget *parent = nullptr);
    ExportOptions options() const;

private:
    QComboBox *m_format = nullptr;
    QSlider *m_quality = nullptr;
    QLabel *m_qualityLabel = nullptr;
    QLineEdit *m_name = nullptr;
    QCheckBox *m_alpha = nullptr;
};

class HelpDialog : public QDialog
{
    Q_OBJECT
public:
    explicit HelpDialog(QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;
};

#endif // UI_DIALOGS_H
