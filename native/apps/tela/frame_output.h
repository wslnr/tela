#pragma once

#include "tela/engine.h"

#include <filesystem>

namespace tela::cli {

void write_frame_sequence(const tela_outputs& outputs, const std::filesystem::path& directory, double fps);

}  // namespace tela::cli
