// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QKeyEvent>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTimer>
#include "Machine.h"

/* Connects RetroShell with a text field. Only those parts of the document that
 * have changed are replaced, because laying out the text is expensive.
 */
class Console : public QObject {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine READ machine WRITE setMachine NOTIFY machineChanged REQUIRED)
    Q_PROPERTY(QQuickTextDocument *document MEMBER document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(bool active MEMBER active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int shell MEMBER shell NOTIFY updated)

    QPointer<Machine> m_machine;
    QPointer<QQuickTextDocument> document;
    bool active = false;
    int shell = 0;                      // 0 = commander, 1 = debugger, 2 = navigator
    QTimer timer;
    QString text;                       // Contents of the document
    qsizetype cursor = -1;              // Position of the highlighted character

public:

    explicit Console(QObject *parent = nullptr);

    Machine *machine() const { return m_machine; }
    void setMachine(Machine *machine);
    void setDocument(QQuickTextDocument *document);
    void setActive(bool active);

    // Passes a key to RetroShell. Returns false if the key is of no use
    Q_INVOKABLE bool press(int key, int modifiers, const QString &text);
    Q_INVOKABLE void type(const QString &text);

    // Types the contents of the clipboard
    Q_INVOKABLE void paste();

Q_SIGNALS:

    void machineChanged();
    void documentChanged();
    void activeChanged();
    void updated();

private:

    void refresh();
};
