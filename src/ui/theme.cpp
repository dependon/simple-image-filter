/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "theme.h"

namespace theme {

QColor accentColor() { return QColor(Accent); }
QColor text2Color()  { return QColor(Text2); }
QColor text3Color()  { return QColor(Text3); }
QColor borderColor() { return QColor(Border); }

QString qss()
{
    return QStringLiteral(R"(
QWidget, QDialog, QMainWindow {
    background: %1;
    color: %4;
    font-family: "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", sans-serif;
    font-size: 13px;
}
QToolTip {
    background: %3; color: %4; border: 1px solid %8; padding: 5px 8px; border-radius: 6px;
}
QPushButton, QToolButton {
    background: %3; color: %4; border: 1px solid %8; border-radius: 6px;
    padding: 6px 12px; min-height: 30px;
}
QPushButton:hover, QToolButton:hover { background: %2; }
QPushButton:pressed, QToolButton:pressed { background: %8; }
QPushButton:disabled, QToolButton:disabled { color: %7; background: %3; border-color: %9; }
QPushButton[primary="true"] {
    background: %5; color: #FFFFFF; border: 1px solid %5; font-weight: 600;
}
QPushButton[primary="true"]:hover { background: #5D9BFA; }
QPushButton[primary="true"]:disabled { background: %6; border-color: %6; color: %7; }
QPushButton[flat="true"], QToolButton[flat="true"] {
    background: transparent; border: 1px solid transparent;
}
QPushButton[flat="true"]:hover, QToolButton[flat="true"]:hover {
    background: %2; border-color: %8;
}
QPushButton[checked="true"], QToolButton[checked="true"], QToolButton:checked {
    background: %6; border: 1px solid %5; color: #9DC0FF;
}
QLabel { color: %4; background: transparent; }
QLabel[muted="true"] { color: %7; }
QLabel[title="true"] { font-size: 20px; font-weight: 600; color: %4; }
QLineEdit, QSpinBox, QComboBox {
    background: %1; color: %4; border: 1px solid %8; border-radius: 6px;
    padding: 5px 9px; min-height: 30px; selection-background-color: %5;
}
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid %5; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { color: %7; border-color: %9; }
QSpinBox::up-button, QSpinBox::down-button, QComboBox::drop-down {
    border: 0; width: 18px; background: transparent;
}
QComboBox QAbstractItemView {
    background: %3; color: %4; border: 1px solid %8; selection-background-color: %6;
    outline: 0; padding: 4px;
}
QCheckBox, QRadioButton { color: %4; spacing: 8px; }
QCheckBox::indicator, QRadioButton::indicator {
    width: 16px; height: 16px; border-radius: 4px;
    border: 1px solid %8; background: %1;
}
QCheckBox::indicator:checked, QRadioButton::indicator:checked {
    background: %5; border: 1px solid %5;
}
QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: %8; }
QSlider::sub-page:horizontal { background: %5; border-radius: 2px; }
QSlider::add-page:horizontal { background: %8; border-radius: 2px; }
QSlider::handle:horizontal {
    width: 14px; height: 14px; margin: -5px 0; border-radius: 7px;
    background: #FFFFFF; border: 3px solid %5;
}
QSlider::handle:horizontal:disabled { background: %7; border-color: %9; }
QTabWidget::pane { border: 0; background: %2; }
QTabBar::tab {
    background: transparent; color: %7; padding: 11px 4px;
    border-bottom: 2px solid transparent; font-size: 13px; min-width: 60px;
}
QTabBar::tab:selected { color: #FFFFFF; font-weight: 600; border-bottom-color: %5; }
QTabBar::tab:hover:!selected { color: %4; }
QTabBar::tab:disabled { color: %9; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
QScrollBar::handle:vertical { background: %8; border-radius: 4px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: %7; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar:horizontal { background: transparent; height: 8px; margin: 0; }
QScrollBar::handle:horizontal { background: %8; border-radius: 4px; min-width: 24px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QFrame#separator { background: %9; border: 0; max-height: 1px; }
QDialog { border: 1px solid %8; }
)")
        .arg(QString::fromLatin1(BgApp), QString::fromLatin1(BgHover), QString::fromLatin1(BgElev),
             QString::fromLatin1(Text1), QString::fromLatin1(Accent), QString::fromLatin1(AccentSoft),
             QString::fromLatin1(Text3), QString::fromLatin1(Border), QString::fromLatin1(BorderSoft));
}

} // namespace theme
