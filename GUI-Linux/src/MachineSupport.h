// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QString>
#include <filesystem>
#include <optional>
#include "VAmiga.h"

// Helpers shared by the source files of class Machine

inline std::filesystem::path
fsPath(const QString &path)
{
    return std::filesystem::path(path.toStdU16String());
}

inline QString
fromPath(const std::filesystem::path &path)
{
    return QString::fromStdU16String(path.u16string());
}

// Returns the location of a file in the app's ROM folder
QString romPath(const QString &name = {});

// Looks up an option by name, e.g., "MON.ZOOM"
std::optional<vamiga::Opt> findOption(const QString &key);
