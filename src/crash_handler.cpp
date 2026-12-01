// rbb - a crash's report (see crash_handler.h).
//
// An exception nothing handled (an access violation in the recompiled code, say) ended the process without a word in
// the log. This filter writes the exception, the faulting address and the call stack, each as rbb.exe+offset and the
// nearest function of rbb.map (the linker's map, written next to rbb.exe by the build: the recompiled game's
// functions are named sub_<guest address>), flushes the log, and writes a minidump to userdata\crashes.

#include "crash_handler.h"

#include <rex/logging.h>
#include <rex/logging/api.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#endif

namespace {

#ifdef _WIN32

std::filesystem::path g_crash_folder;

struct MapSymbol {
  uint64_t rva;
  std::string name;
};

// rbb.map's symbols (lld-link /MAP: "Address Size Align Out In Symbol", the address with the image base), sorted.
std::vector<MapSymbol> LoadMap(uint64_t image_base) {
  std::vector<MapSymbol> symbols;
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::filesystem::path map = std::filesystem::path(exe).parent_path() / "rbb.map";
  std::ifstream in(map);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    std::string address, size, align, out_section;
    if (!(fields >> address >> size >> align)) continue;
    char* end = nullptr;
    const uint64_t va = std::strtoull(address.c_str(), &end, 16);
    if (!end || *end != 0 || va < image_base) continue;
    std::string token, last;
    while (fields >> token) last = token;
    if (last.empty() || last.find(".obj") != std::string::npos || last.find(':') != std::string::npos) continue;
    symbols.push_back({va - image_base, last});
  }
  std::sort(symbols.begin(), symbols.end(), [](const MapSymbol& a, const MapSymbol& b) { return a.rva < b.rva; });
  return symbols;
}

std::string Describe(uint64_t address, const std::vector<MapSymbol>& symbols) {
  HMODULE module = nullptr;
  char text[512];
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(address), &module)) {
    std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(address));
    return text;
  }
  char path[MAX_PATH];
  GetModuleFileNameA(module, path, MAX_PATH);
  const char* name = std::strrchr(path, '\\') ? std::strrchr(path, '\\') + 1 : path;
  const uint64_t rva = address - reinterpret_cast<uint64_t>(module);
  std::string symbol;
  if (module == GetModuleHandleW(nullptr) && !symbols.empty()) {
    auto it = std::upper_bound(symbols.begin(), symbols.end(), rva,
                               [](uint64_t value, const MapSymbol& s) { return value < s.rva; });
    if (it != symbols.begin()) {
      --it;
      char offset[32];
      std::snprintf(offset, sizeof(offset), "+0x%llx", static_cast<unsigned long long>(rva - it->rva));
      symbol = " (" + it->name + offset + ")";
    }
  }
  std::snprintf(text, sizeof(text), "%s+0x%llx%s", name, static_cast<unsigned long long>(rva), symbol.c_str());
  return text;
}

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* info) {
  static volatile LONG entered = 0;
  if (InterlockedExchange(&entered, 1)) return EXCEPTION_CONTINUE_SEARCH;
  const EXCEPTION_RECORD* record = info->ExceptionRecord;
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(reinterpret_cast<uint8_t*>(dos) + dos->e_lfanew);
  const std::vector<MapSymbol> symbols = LoadMap(nt->OptionalHeader.ImageBase);
  const uint64_t pc = reinterpret_cast<uint64_t>(record->ExceptionAddress);
  std::string access;
  if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
    char text[96];
    std::snprintf(text, sizeof(text), " (%s 0x%llx)",
                  record->ExceptionInformation[0] == 0 ? "reading" : record->ExceptionInformation[0] == 1 ? "writing"
                                                                                                         : "executing",
                  static_cast<unsigned long long>(record->ExceptionInformation[1]));
    access = text;
  }
  REXLOG_ERROR("[crash] exception 0x{:08X}{} at {} on thread {}{}", static_cast<uint32_t>(record->ExceptionCode), access,
               Describe(pc, symbols), GetCurrentThreadId(),
               symbols.empty() ? " (no rbb.map next to rbb.exe: offsets only)" : "");
  // The call stack, unwound from the exception's context.
  CONTEXT context = *info->ContextRecord;
  for (int frame = 0; frame < 32 && context.Rip; ++frame) {
    REXLOG_ERROR("[crash]   #{} {}", frame, Describe(context.Rip, symbols));
    DWORD64 image_base = 0;
    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
    if (!function) {
      context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
      context.Rsp += 8;
      continue;
    }
    void* handler_data = nullptr;
    DWORD64 establisher = 0;
    RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context, &handler_data, &establisher,
                     nullptr);
  }
  // A minidump for a closer look.
  std::error_code ec;
  std::filesystem::create_directories(g_crash_folder, ec);
  char name[64];
  std::time_t now = std::time(nullptr);
  std::strftime(name, sizeof(name), "rbb_%Y%m%d_%H%M%S.dmp", std::localtime(&now));
  const std::filesystem::path dump = g_crash_folder / name;
  HANDLE file = CreateFileW(dump.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    MINIDUMP_EXCEPTION_INFORMATION exception{GetCurrentThreadId(), info, FALSE};
    if (MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpWithThreadInfo, &exception,
                          nullptr, nullptr)) {
      REXLOG_ERROR("[crash] minidump: {}", dump.string());
    }
    CloseHandle(file);
  }
  rex::FlushLogging();
  return EXCEPTION_CONTINUE_SEARCH;
}

#endif

}  // namespace

namespace rbb {

void InstallCrashHandler(const std::filesystem::path& user_data_root) {
#ifdef _WIN32
  g_crash_folder = user_data_root / "crashes";
  SetUnhandledExceptionFilter(CrashFilter);
  REXLOG_INFO("[crash] crash reports on: the log, and minidumps in {}", g_crash_folder.string());
#else
  (void)user_data_root;
#endif
}

}  // namespace rbb
