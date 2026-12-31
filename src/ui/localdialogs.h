/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 局部编辑对话框：局部调整（蒙版 + 局部效果）、消除修复、文档透视校正。
 */
#ifndef UI_LOCALDIALOGS_H
#define UI_LOCALDIALOGS_H

#include "core/localedit.h"
#include "localviews.h"

#include <QDialog>
#include <QImage>

class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QWidget;

class LocalAdjustDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LocalAdjustDialog(const QImage &image, QWidget *parent = nullptr);

    QImage applyTo(const QImage &base) const;
    LocalAdjustView *view() const { return m_view; }
    LocalEdit::LocalEffect effect() const;
    int strength() const;

private:
    LocalAdjustView *m_view = nullptr;
    QComboBox *m_effect = nullptr;
    QSlider *m_strength = nullptr;
    QLabel *m_strengthLabel = nullptr;
    QLabel *m_toolHint = nullptr;
    QWidget *m_brushBox = nullptr;
};

class RepairDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RepairDialog(const QImage &image, QWidget *parent = nullptr);

    QImage applyTo(const QImage &base) const;
    RepairView *view() const { return m_view; }
    LocalEdit::RepairMode mode() const;

private:
    RepairView *m_view = nullptr;
    QComboBox *m_mode = nullptr;
    QLabel *m_modeHint = nullptr;
};

class PerspectiveDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PerspectiveDialog(const QImage &image, QWidget *parent = nullptr);

    QImage applyTo(const QImage &base) const;
    PerspectiveView *view() const { return m_view; }
    int scanMode() const;
    QString outputInfoText() const;

private:
    void updateOutputInfo();
    void autoDetectBorder();

    PerspectiveView *m_view = nullptr;
    QComboBox *m_scanMode = nullptr;
    QLabel *m_outputInfo = nullptr;
    QLabel *m_detectStatus = nullptr;
    QPushButton *m_autoDetect = nullptr;
    QImage m_image;
};

#endif // UI_LOCALDIALOGS_H
