// rbb - installing the game from its Xbox Live Arcade package (see package_install.h).
//
// Rock Band Blitz comes as an Xbox Live Arcade package (an STFS "LIVE"/"PIRS"/"CON " file), not a disc. The
// launcher's first run takes the player's own package and runs rbb.exe in this tool mode, which reads it with the
// SDK's STFS reader (StfsContainerDevice, as its vfs_dump) and writes its files into assets\: each as name.part,
// renamed when complete, default.xex last so that its presence marks a complete installation. Before anything is
// written, the package must be this game's (title 5841122D, an arcade title).
//
// Standard output, one line each, for the launcher (recomp_launcher patch, install.cpp):
//   total <bytes>             the files' size
//   file <bytes done> <path>  before each file (UTF-8, relative)
//   done                      all written
//   error <kind> <detail>     kind: open, notpackage, othergame, noexecutable, write
// The exit code is 0 when done, 1 otherwise.

#include "package_install.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/stfs_container_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/system/xcontent.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "project.h"

REXCVAR_DEFINE_STRING(extract_game_package, "", "RBB",
                      "Tool mode: the game's Xbox Live Arcade package to install (with extract_game_package_to)");
REXCVAR_DEFINE_STRING(extract_game_package_to, "", "RBB", "Tool mode: the folder the package's files go to");

using rex::X_STATUS;

namespace {

constexpr uint32_t kTitleId = 0x5841122D;

void Emit(const std::string& line) {
  const std::string text = line + "\n";
#ifdef _WIN32
  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out && out != INVALID_HANDLE_VALUE) {
    DWORD written = 0;
    WriteFile(out, text.data(), DWORD(text.size()), &written, nullptr);
    return;
  }
#endif
  std::fwrite(text.data(), 1, text.size(), stdout);
  std::fflush(stdout);
}

bool Fail(const std::string& kind, const std::string& detail) {
  Emit("error " + kind + " " + detail);
  REXLOG_ERROR("[install] {}: {}", kind, detail);
  return false;
}

struct Item {
  rex::filesystem::Entry* entry;
  std::string path;  // relative, with backslashes as the device gives them
};

void Collect(rex::filesystem::Entry* entry, std::vector<Item>& files, std::vector<std::string>& folders) {
  for (auto& child : entry->children()) {
    std::string path = child->path();
    while (!path.empty() && (path.front() == '\\' || path.front() == '/')) path.erase(path.begin());
    if (child->attributes() & rex::filesystem::kFileAttributeDirectory) {
      folders.push_back(path);
      Collect(child.get(), files, folders);
    } else {
      files.push_back({child.get(), path});
    }
  }
}

// The device's paths use backslashes; on Linux a backslash is an ordinary character in a file name, so they become
// slashes there (gen\\main_xbox.hdr is gen/main_xbox.hdr, not one file named "gen\\main_xbox.hdr").
std::filesystem::path HostRelative(std::string path) {
#ifndef _WIN32
  std::replace(path.begin(), path.end(), '\\', '/');
#endif
  return rex::to_path(path);
}

bool Extract() {
  const std::filesystem::path package = rex::to_path(REXCVAR_GET(extract_game_package));
  const std::filesystem::path destination = rex::to_path(REXCVAR_GET(extract_game_package_to));
  auto header = rex::filesystem::StfsContainerDevice::ReadPackageHeader(package);
  if (!header) return Fail("notpackage", rex::path_to_utf8(package));
  const uint32_t title = header->metadata.execution_info.title_id;
  if (title != kTitleId) {
    char text[16];
    std::snprintf(text, sizeof(text), "%08X", title);
    return Fail("othergame", text);
  }
  if (header->metadata.content_type != rex::system::XContentType::kArcadeTitle) {
    return Fail("notpackage", "not the game's arcade package (an add-on or a save?)");
  }
  rex::filesystem::StfsContainerDevice device("", package);
  if (!device.Initialize()) return Fail("open", rex::path_to_utf8(package));
  rex::filesystem::Entry* root = device.ResolvePath("/");
  if (!root) return Fail("open", "no root folder");
  std::vector<Item> files;
  std::vector<std::string> folders;
  Collect(root, files, folders);
  // The executable last: its presence marks a complete installation.
  auto same = [](const std::string& a, const char* b) {
    return std::equal(a.begin(), a.end(), b, b + std::strlen(b),
                      [](char x, char y) { return std::tolower(uint8_t(x)) == std::tolower(uint8_t(y)); });
  };
  auto xex = std::find_if(files.begin(), files.end(), [&](const Item& item) { return same(item.path, GAME_XEX); });
  if (xex == files.end()) return Fail("noexecutable", GAME_XEX);
  std::rotate(xex, xex + 1, files.end());
  uint64_t total = 0;
  for (const Item& item : files) total += item.entry->size();
  Emit("total " + std::to_string(total));

  std::error_code ec;
  std::filesystem::create_directories(destination, ec);
  for (const std::string& folder : folders) std::filesystem::create_directories(destination / HostRelative(folder), ec);
  std::vector<uint8_t> buffer(4u << 20);
  uint64_t done = 0;
  for (const Item& item : files) {
    Emit("file " + std::to_string(done) + " " + item.path);
    const std::filesystem::path target = destination / HostRelative(item.path);
    std::filesystem::path part = target;
    part += ".part";
    rex::filesystem::File* in = nullptr;
    if (item.entry->Open(rex::filesystem::FileAccess::kFileReadData, &in) != X_STATUS_SUCCESS || !in) {
      return Fail("open", item.path);
    }
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    if (!out) {
      in->Destroy();
      return Fail("write", rex::path_to_utf8(part));
    }
    const uint64_t size = item.entry->size();
    for (uint64_t offset = 0; offset < size;) {
      const size_t chunk = size_t(std::min<uint64_t>(buffer.size(), size - offset));
      size_t read = 0;
      if (in->ReadSync(std::span<uint8_t>(buffer.data(), chunk), size_t(offset), &read) != X_STATUS_SUCCESS || read == 0) {
        in->Destroy();
        out.close();
        std::filesystem::remove(part, ec);
        return Fail("open", item.path);
      }
      out.write(reinterpret_cast<const char*>(buffer.data()), std::streamsize(read));
      offset += read;
      done += read;
      if ((offset & ((64u << 20) - 1)) < read) Emit("file " + std::to_string(done) + " " + item.path);
    }
    in->Destroy();
    out.close();
    if (!out) {
      std::filesystem::remove(part, ec);
      return Fail("write", rex::path_to_utf8(target));
    }
    std::filesystem::rename(part, target, ec);
    if (ec) return Fail("write", rex::path_to_utf8(target));
  }
  Emit("done");
  REXLOG_INFO("[install] {} files ({} bytes) from {} into {}", files.size(), total, rex::path_to_utf8(package),
              rex::path_to_utf8(destination));
  return true;
}

}  // namespace

namespace rbb {

void RepairInstalledNames(const std::filesystem::path& game_root) {
#ifndef _WIN32
  // Linux builds before this fix wrote each file of a subfolder as one file named "gen\\main_xbox.hdr" in the
  // game's folder: moved where they belong.
  std::error_code ec;
  std::vector<std::filesystem::path> wrong;
  for (const auto& entry : std::filesystem::directory_iterator(game_root, ec)) {
    if (entry.path().filename().string().find('\\') != std::string::npos) wrong.push_back(entry.path());
  }
  int moved = 0;
  for (const auto& from : wrong) {
    const std::filesystem::path to = game_root / HostRelative(from.filename().string());
    std::filesystem::create_directories(to.parent_path(), ec);
    if (std::filesystem::exists(to, ec)) {
      std::filesystem::remove(from, ec);
      continue;
    }
    std::filesystem::rename(from, to, ec);
    if (ec) {
      REXLOG_ERROR("[install] could not move {} to {}: {}", rex::path_to_utf8(from), rex::path_to_utf8(to), ec.message());
    } else {
      ++moved;
    }
  }
  if (moved) REXLOG_INFO("[install] {} files of an earlier Linux installation moved into their folders", moved);
#else
  (void)game_root;
#endif
}

bool PackageInstallRequested() { return !REXCVAR_GET(extract_game_package).empty(); }

bool RunPackageInstallToolMode() {
  if (!PackageInstallRequested()) return false;
  if (REXCVAR_GET(extract_game_package_to).empty()) {
    Fail("write", "extract_game_package_to is not set");
  } else if (Extract()) {
    return true;
  }
  rex::FlushLogging();
#ifdef _WIN32
  ExitProcess(1);
#else
  std::exit(1);
#endif
}

}  // namespace rbb
