#include "frame_output.h"

#include "engine/media.h"
#include "core/os.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace tela::cli {
namespace fs = std::filesystem;

void write_frame_sequence(const tela_outputs& outputs, const fs::path& directory, double fps) {
  if (!outputs.frames || outputs.frame_count <= 0 || outputs.width <= 0 || outputs.height <= 0)
    throw std::runtime_error("frame output requires decoded RGB frames with positive dimensions");
  if (!std::isfinite(fps) || fps <= 0.0)
    throw std::runtime_error("frame output requires a finite positive FPS");
  const std::size_t width = static_cast<std::size_t>(outputs.width);
  const std::size_t height = static_cast<std::size_t>(outputs.height);
  if (width > std::numeric_limits<std::size_t>::max() / height / 3)
    throw std::runtime_error("frame output dimensions overflow addressable memory");
  const std::size_t frame_bytes = width * height * 3;
  if (static_cast<std::size_t>(outputs.frame_count) >
      std::numeric_limits<std::size_t>::max() / frame_bytes)
    throw std::runtime_error("frame output size overflows addressable memory");

  fs::path staging = directory;
  staging += ".tmp";
  std::error_code ec;
  if (fs::exists(directory, ec) || ec)
    throw std::runtime_error("frame output destination already exists: " + directory.string());
  if (!fs::create_directory(staging, ec) || ec)
    throw std::runtime_error("cannot create frame output staging directory: " + staging.string());

  struct Cleanup {
    fs::path path;
    bool committed = false;
    ~Cleanup() {
      if (!committed) {
        std::error_code ignored;
        fs::remove_all(path, ignored);
      }
    }
  } cleanup{staging};

  std::ostringstream manifest;
  manifest << "{\n  \"version\": 1,\n  \"fps\": " << std::setprecision(17) << fps
           << ",\n  \"frames\": [\n";
  for (int i = 0; i < outputs.frame_count; ++i) {
    std::ostringstream name;
    name << std::setw(6) << std::setfill('0') << i << ".png";
    const std::string filename = name.str();
    const std::uint8_t* rgb = outputs.frames + static_cast<std::size_t>(i) * frame_bytes;
    engine::write_png(rgb, outputs.width, outputs.height, staging / filename);
    manifest << "    \"" << filename << "\"" << (i + 1 == outputs.frame_count ? "\n" : ",\n");
  }
  manifest << "  ]\n}\n";
  const fs::path manifest_path = staging / "manifest.json";
  std::FILE* raw = os::open_file_write(manifest_path);
  if (!raw) throw std::runtime_error("cannot create frame output manifest");
  struct FileCloser {
    void operator()(std::FILE* file) const noexcept { std::fclose(file); }
  };
  std::unique_ptr<std::FILE, FileCloser> out(raw);
  const std::string data = manifest.str();
  if (std::fwrite(data.data(), 1, data.size(), out.get()) != data.size() || std::fflush(out.get()) != 0)
    throw std::runtime_error("cannot write frame output manifest");
  os::sync_file(out.get(), manifest_path);
  if (std::fclose(out.release()) != 0) throw std::runtime_error("cannot close frame output manifest");

  os::atomic_replace(staging, directory);
  cleanup.committed = true;
}

}  // namespace tela::cli
