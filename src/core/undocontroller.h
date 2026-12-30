/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef UNDOCONTROLLER_H
#define UNDOCONTROLLER_H

#include <QImage>
#include <QObject>
#include <QString>
#include <QUndoStack>

class UndoController : public QObject
{
    Q_OBJECT
public:
    explicit UndoController(int maxSteps = 50, QObject *parent = nullptr);

    void setInitial(const QImage &image);
    void push(const QImage &before, const QImage &after, const QString &label);
    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;
    QImage initialImage() const;
    int count() const;
    int maxSteps() const { return m_stack.undoLimit(); }
    void clear();

signals:
    void imageChanged(const QImage &image, const QString &label);
    void stateChanged(bool canUndo, bool canRedo, int steps);

private:
    QUndoStack m_stack;
    QImage m_initial;
};

#endif // UNDOCONTROLLER_H
