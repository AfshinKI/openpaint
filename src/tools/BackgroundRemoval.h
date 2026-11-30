// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Fill.h"
namespace openpaint {
// Removes border-connected pixels similar to the most common perimeter color.
FillResult removeBackground(const QImage& source, int tolerance,
                            const std::shared_ptr<std::atomic_bool>& cancelled,
                            const QRegion& selection = {});
} // namespace openpaint
