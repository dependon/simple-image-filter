/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "undocontroller.h"

#include <QUndoCommand>

namespace {
class ImageChangeCommand : public QUndoCommand
{
public:
    ImageChangeCommand(const QImage &before, const QImage &after,
                       const QString &label, UndoController *controller)
        : QUndoCommand(label), m_before(before), m_after(after), m_controller(controller) {}

    void undo() override { emit m_controller->imageChanged(m_before, text()); }
    void redo() override { emit m_controller->imageChanged(m_after, text()); }

private:
    QImage m_before;
    QImage m_after;
    UndoController *m_controller;
};
} // namespace

UndoController::UndoController(int maxSteps, QObject *parent)
    : QObject(parent)
{
    m_stack.setUndoLimit(maxSteps);
    connect(&m_stack, &QUndoStack::canUndoChanged, this, [this] {
        emit stateChanged(canUndo(), canRedo(), count());
    });
    connect(&m_stack, &QUndoStack::canRedoChanged, this, [this] {
        emit stateChanged(canUndo(), canRedo(), count());
    });
    connect(&m_stack, &QUndoStack::indexChanged, this, [this] {
        emit stateChanged(canUndo(), canRedo(), count());
    });
}

void UndoController::setInitial(const QImage &image)
{
    m_initial = image;
    m_stack.clear();
    emit imageChanged(image, QString());
    emit stateChanged(false, false, 0);
}

void UndoController::push(const QImage &before, const QImage &after, const QString &label)
{
    if (before.isNull() || after.isNull() || before == after)
        return;
    m_stack.push(new ImageChangeCommand(before, after, label, this));
    emit stateChanged(canUndo(), canRedo(), count());
}

void UndoController::undo()
{
    if (m_stack.canUndo())
        m_stack.undo();
}

void UndoController::redo()
{
    if (m_stack.canRedo())
        m_stack.redo();
}

bool UndoController::canUndo() const { return m_stack.canUndo(); }
bool UndoController::canRedo() const { return m_stack.canRedo(); }
int UndoController::count() const { return m_stack.index(); }

QImage UndoController::initialImage() const { return m_initial; }

void UndoController::clear()
{
    m_stack.clear();
    emit stateChanged(false, false, 0);
}
