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
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <atomic>
#include <filesystem>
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
    // The link.exe format lld-link writes: "0001:00000000  name  0000000140001000 f  object".
    {
      std::istringstream fields(line);
      std::string section, name, address;
      if (fields >> section >> name >> address && section.find(':') != std::string::npos && address.size() == 16) {
        char* end = nullptr;
        const uint64_t va = std::strtoull(address.c_str(), &end, 16);
        if (end && *end == 0 && va >= image_base) symbols.push_back({va - image_base, name});
        continue;
      }
    }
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

#else

// Linux: SIGSEGV, SIGILL, SIGBUS, SIGFPE and SIGABRT that nothing handled (the SDK's own handler takes guest memory's
// faults first and passes the rest on, the rexglue-sdk patch): the signal, the faulting address, the call stack as
// module+offset and the nearest function of rbb.map (written next to rbb by the linker), then the system's default
// action (a core dump where the system keeps them).

struct MapSymbol {
  uint64_t offset;
  std::string name;
};

// rbb.map (ld.lld -Map: "VMA LMA Size Align Out In Symbol"; a position-independent executable's addresses start at 0).
std::vector<MapSymbol> LoadMap(const std::filesystem::path& map) {
  std::vector<MapSymbol> symbols;
  std::ifstream in(map);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    std::string vma, lma, size, align;
    if (!(fields >> vma >> lma >> size >> align)) continue;
    char* end = nullptr;
    const uint64_t address = std::strtoull(vma.c_str(), &end, 16);
    if (!end || *end != 0) continue;
    // The rest: a section (".text"), an input ("obj.o:(.text.sub_82000000)") or a symbol, demangled ("sub_82000000(
    // PPCContext&, unsigned char*)": its name up to the parenthesis).
    std::string rest;
    std::getline(fields >> std::ws, rest);
    if (rest.empty() || rest[0] == '.' || rest[0] == '<' || rest.find(":(") != std::string::npos) continue;
    symbols.push_back({address, rest.substr(0, rest.find('('))});
  }
  std::sort(symbols.begin(), symbols.end(), [](const MapSymbol& a, const MapSymbol& b) { return a.offset < b.offset; });
  return symbols;
}

std::vector<MapSymbol> g_symbols;
std::filesystem::path g_executable;
char g_alternate_stack[64 * 1024];

std::string Describe(uint64_t address) {
  char text[512];
  Dl_info info = {};
  if (!dladdr(reinterpret_cast<void*>(address), &info) || !info.dli_fbase) {
    std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(address));
    return text;
  }
  const char* path = info.dli_fname ? info.dli_fname : "?";
  const char* name = std::strrchr(path, '/') ? std::strrchr(path, '/') + 1 : path;
  const uint64_t offset = address - reinterpret_cast<uint64_t>(info.dli_fbase);
  std::string symbol;
  if (info.dli_fname && std::filesystem::path(info.dli_fname).filename() == g_executable.filename() &&
      !g_symbols.empty()) {
    auto it = std::upper_bound(g_symbols.begin(), g_symbols.end(), offset,
                               [](uint64_t value, const MapSymbol& s) { return value < s.offset; });
    if (it != g_symbols.begin()) {
      --it;
      char at[32];
      std::snprintf(at, sizeof(at), "+0x%llx", static_cast<unsigned long long>(offset - it->offset));
      symbol = " (" + it->name + at + ")";
    }
  } else if (info.dli_sname && info.dli_saddr) {
    char at[32];
    std::snprintf(at, sizeof(at), "+0x%llx",
                  static_cast<unsigned long long>(address - reinterpret_cast<uint64_t>(info.dli_saddr)));
    symbol = std::string(" (") + info.dli_sname + at + ")";
  }
  std::snprintf(text, sizeof(text), "%s+0x%llx%s", name, static_cast<unsigned long long>(offset), symbol.c_str());
  return text;
}

void OnSignal(int number, siginfo_t* info, void* context) {
  static std::atomic<bool> entered{false};
  if (!entered.exchange(true)) {
    uint64_t pc = 0;
#if defined(__x86_64__)
    pc = uint64_t(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
    pc = uint64_t(static_cast<ucontext_t*>(context)->uc_mcontext.pc);
#endif
    REXLOG_ERROR("[crash] signal {} ({}) at {}, address 0x{:x}, thread {}{}", number, strsignal(number), Describe(pc),
                 reinterpret_cast<uint64_t>(info ? info->si_addr : nullptr), long(syscall(SYS_gettid)),
                 g_symbols.empty() ? " (no rbb.map next to rbb: offsets only)" : "");
    void* frames[40];
    const int count = backtrace(frames, 40);
    // The first frames are this handler's and the signal's trampoline.
    for (int i = 0; i < count; ++i) {
      REXLOG_ERROR("[crash]   #{} {}", i, Describe(reinterpret_cast<uint64_t>(frames[i])));
    }
    rex::FlushLogging();
  }
  // The system's own action, when the instruction runs again (or now, for a signal raised on purpose).
  signal(number, SIG_DFL);
  if (info && info->si_code <= 0) raise(number);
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
  std::error_code ec;
  g_executable = std::filesystem::read_symlink("/proc/self/exe", ec);
  g_symbols = LoadMap(g_executable.parent_path() / "rbb.map");
  stack_t stack = {};
  stack.ss_sp = g_alternate_stack;
  stack.ss_size = sizeof(g_alternate_stack);
  sigaltstack(&stack, nullptr);  // the main thread's: a stack overflow there is reported too
  struct sigaction action = {};
  action.sa_sigaction = OnSignal;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  for (int number : {SIGSEGV, SIGILL, SIGBUS, SIGFPE, SIGABRT}) sigaction(number, &action, nullptr);
  REXLOG_INFO("[crash] crash reports on: the log ({} symbols from rbb.map)", g_symbols.size());
#endif
}

}  // namespace rbb
