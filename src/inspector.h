// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "config.h"
#include "input.h"

#include <filesystem>

namespace vc::Inspector {

// Returns whether the trainer menu is currently open.
bool IsOpen();

// Left-docked Vice-Neon Trainer menu (F11 / LB+RB+Y).
// Polls hardware keyboard + XInput slots 0..3 once per rendered ImGui frame.
// Sets *open = false when closed via B / Backspace / Right-Click or auto-hide on tour start.
void Render(bool* open, Config& config, const std::filesystem::path& moduleDir);

} // namespace vc::Inspector
