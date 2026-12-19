// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "DisplayMode.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QWindow>
#include <cmath>

// The state to restore
static QJsonObject original;

static QString
run(const QStringList &args)
{
    QProcess process;
    process.start("hyprctl", args);
    if (!process.waitForFinished(2000)) { process.kill(); process.waitForFinished(500); return {}; }
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

static QJsonObject
monitorOf(const QWindow *window)
{
    if (!window || !window->screen() || qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) return {};

    const auto monitors = QJsonDocument::fromJson(run({ "-j", "monitors" }).toUtf8()).array();
    for (const auto &monitor : monitors) {
        if (monitor.toObject()["name"].toString() == window->screen()->name()) return monitor.toObject();
    }
    return {};
}

QString
DisplayMode::findMode(const QJsonObject &monitor)
{
    static const QRegularExpression format(R"(^(\d+)x(\d+)@([\d.]+))");
    const int width = monitor["width"].toInt(), height = monitor["height"].toInt();
    QString result;
    double best = -1;

    for (const auto &entry : monitor["availableModes"].toArray()) {

        const auto match = format.match(entry.toString());
        if (!match.hasMatch()) continue;

        // Accept 50 Hz and its multiples
        const double rate = match.captured(3).toDouble();
        const double factor = std::round(rate / 50.0);
        if (factor < 1 || std::abs(rate - 50.0 * factor) > 0.3 * factor) continue;

        // Prefer a similar resolution, but never go below 720 lines
        const int w = match.captured(1).toInt(), h = match.captured(2).toInt();
        if (h < 720 || w > width || h > height) continue;
        const double score = double(w) * h + factor;
        if (score > best) {
            best = score;
            result = QString("%1x%2@%3").arg(w).arg(h).arg(match.captured(3));
        }
    }
    return result;
}

QStringList
DisplayMode::command(const QJsonObject &monitor, const QString &mode, bool lua)
{
    const QString name = monitor["name"].toString();
    const QString position = QString("%1x%2").arg(monitor["x"].toInt()).arg(monitor["y"].toInt());
    const QString scale = QString::number(monitor["scale"].toDouble(1.0));
    const int transform = monitor["transform"].toInt();

    if (lua) {
        return { "eval", QString(R"(hl.monitor({ output = "%1", mode = "%2", position = "%3", scale = %4, transform = %5 }))")
            .arg(name, mode, position, scale).arg(transform) };
    }
    return { "keyword", "monitor", QString("%1,%2,%3,%4,transform,%5").arg(name, mode, position, scale).arg(transform) };
}

static bool
apply(const QJsonObject &monitor, const QString &mode)
{
    // Newer versions of Hyprland are configured in Lua and know no keywords
    return run(DisplayMode::command(monitor, mode, true)) == "ok"
        || run(DisplayMode::command(monitor, mode, false)) == "ok";
}

bool
DisplayMode::isSupported(const QWindow *window)
{
    return !findMode(monitorOf(window)).isEmpty();
}

bool
DisplayMode::enter(const QWindow *window)
{
    if (!original.isEmpty()) return true;

    const auto monitor = monitorOf(window);
    const QString mode = findMode(monitor);
    if (mode.isEmpty() || !apply(monitor, mode)) return false;
    original = monitor;
    return true;
}

void
DisplayMode::leave()
{
    if (original.isEmpty()) return;

    apply(original, QString("%1x%2@%3").arg(original["width"].toInt()).arg(original["height"].toInt())
          .arg(original["refreshRate"].toDouble(), 0, 'f', 2));
    original = {};
}
