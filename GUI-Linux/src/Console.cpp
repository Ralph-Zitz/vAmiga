// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Console.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QTextCursor>
#include <QTextDocument>
#include <algorithm>
#include "VAmiga.h"

using namespace vamiga;

Console::Console(QObject *parent) : QObject(parent)
{
    // Scripts may print a lot. One update per redraw is sufficient
    timer.setSingleShot(true);
    timer.setInterval(15);
    connect(&timer, &QTimer::timeout, this, &Console::refresh);
}

void
Console::setMachine(Machine *machine)
{
    if (m_machine == machine) return;
    m_machine = machine;
    if (machine) connect(machine, &Machine::consoleChanged, this, [this] {
        if (active && !timer.isActive()) timer.start();
    });
    Q_EMIT machineChanged();
}

void
Console::setDocument(QQuickTextDocument *doc)
{
    if (document == doc) return;
    document = doc;
    text.clear();
    cursor = -1;
    if (doc) doc->textDocument()->setUndoRedoEnabled(false);
    Q_EMIT documentChanged();
    if (active) refresh();
}

void
Console::setActive(bool value)
{
    if (active == value) return;
    active = value;
    Q_EMIT activeChanged();
    if (active) refresh();
}

void
Console::refresh()
{
    if (!m_machine || !document) return;

    const auto &api = m_machine->core()->retroShell;
    const auto info = api.getInfo();
    const QString current = QString::fromStdString(api.text());
    const qsizetype position = current.size() + info.cursorRel - 1;

    // Find the first character to replace
    const auto limit = std::min(text.size(), current.size());
    qsizetype first = std::mismatch(text.begin(), text.begin() + limit, current.begin()).first - text.begin();
    if (cursor >= 0) first = std::min(first, cursor);
    if (position >= 0) first = std::min(first, position);

    QTextCursor editor(document->textDocument());
    editor.beginEditBlock();
    editor.setPosition(int(first));
    editor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);

    const QTextCharFormat plain;
    if (position >= 0 && position < current.size()) {
        QTextCharFormat highlight;
        highlight.setBackground(QColor(255, 255, 255, 128));
        editor.insertText(current.mid(first, position - first), plain);
        editor.insertText(current.mid(position, 1), highlight);
        editor.insertText(current.mid(position + 1), plain);
        cursor = position;
    } else {
        editor.insertText(current.mid(first), plain);
        cursor = -1;
    }
    editor.endEditBlock();
    text = current;
    shell = int(info.console);
    Q_EMIT updated();
}

bool
Console::press(int key, int modifiers, const QString &input)
{
    if (!m_machine) return false;
    auto &api = m_machine->core()->retroShell;
    const bool shift = modifiers & Qt::ShiftModifier;
    const bool ctrl = modifiers & Qt::ControlModifier;

    const auto special = [&](RSKey k) { api.press(k, shift); return true; };
    switch (key) {
        case Qt::Key_A: if (ctrl) return special(RSKey::HOME); break;
        case Qt::Key_E: if (ctrl) return special(RSKey::END); break;
        case Qt::Key_K: if (ctrl) return special(RSKey::CUT); break;
        case Qt::Key_Up: return special(RSKey::UP);
        case Qt::Key_Down: return special(RSKey::DOWN);
        case Qt::Key_Left: return special(RSKey::LEFT);
        case Qt::Key_Right: return special(RSKey::RIGHT);
        case Qt::Key_PageUp: return special(RSKey::PAGE_UP);
        case Qt::Key_PageDown: return special(RSKey::PAGE_DOWN);
        case Qt::Key_Home: return special(RSKey::HOME);
        case Qt::Key_End: return special(RSKey::END);
        case Qt::Key_Backspace: return special(RSKey::BACKSPACE);
        case Qt::Key_Delete: return special(RSKey::DEL);
        case Qt::Key_Return: case Qt::Key_Enter: return special(RSKey::RETURN);
        case Qt::Key_Tab: case Qt::Key_Backtab: return special(RSKey::TAB);
        default: break;
    }
    if (input.isEmpty()) return false;
    const auto bytes = input.toUtf8();
    if (bytes.size() > 1) api.press(bytes.toStdString()); else api.press(bytes.at(0));
    return true;
}

void
Console::type(const QString &input)
{
    if (m_machine && !input.isEmpty()) m_machine->core()->retroShell.press(input.toStdString());
}

void
Console::paste()
{
    type(QGuiApplication::clipboard()->text());
}
