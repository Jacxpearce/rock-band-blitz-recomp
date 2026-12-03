// rbb - the hitch report (see hitch_report.h).
//
// The game's frames are counted by NativeXRenderer (GuestFrames: the game's Present calls). A watch thread looks at
// the count every few milliseconds; when it has not moved for rbb_hitch_ms, every guest thread is sampled in turn
// (Linux: a SIGPROF to the thread, whose handler unwinds its own stack; Windows: the thread suspended, its stack
// unwound, the thread resumed) until the next frame, for at most kMaxSampledMs. Nothing is sampled between hitches.
// Each sample's host return addresses become the recompiled game's functions by PPCFuncMappings (the guest address
// of every recompiled function and its host function, sorted by host address: the nearest function below an
// address). The report: the hitch's length, and for every thread that did more than wait, what it did most (the
// innermost game function, "self"), the game functions most often on its stack ("total"), and its most common call
// stacks. Off by default (rbb_hitch_report); a diagnostic for a player to send.

#include "hitch_report.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xthread.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <link.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <time.h>
#include <ucontext.h>
#endif

extern PPCFuncMapping PPCFuncMappings[];

REXCVAR_DEFINE_BOOL(rbb_hitch_report, false, "RBB",
                    "Log where the game spends a frame that takes longer than rbb_hitch_ms (a diagnostic: the game's "
                    "threads are sampled while it waits for the frame); with NativeXRenderer");
REXCVAR_DEFINE_INT32(rbb_hitch_ms, 40, "RBB", "With rbb_hitch_report: a frame this long (milliseconds) is a hitch");

namespace {

constexpr int kMaxFrames = 96;           // host frames kept per sample
constexpr size_t kMaxSamples = 8000;     // per hitch
constexpr int kMaxSampledMs = 8000;      // a longer stall (a loading screen) is sampled for this long
constexpr int kMaxReports = 40;          // per session
constexpr int kRoundIntervalMs = 3;      // between two rounds over the threads

struct Sample {
  uint16_t thread = 0;
  uint16_t count = 0;
  uintptr_t pcs[kMaxFrames];  // [0]: where the thread was; then return addresses, innermost first
};

// ---- Host address -> recompiled function -------------------------------------------------------------------------

struct HostFunction {
  uintptr_t host;
  uint32_t guest;
};

std::vector<HostFunction> g_guest_functions;   // in the executable (the recompiled code), by host address
std::vector<HostFunction> g_import_functions;  // the kernel's imports (in the SDK's library), by host address
uintptr_t g_exe_begin = 0, g_exe_end = 0;

#ifdef _WIN32
void FindExecutable() {
  auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
  g_exe_begin = reinterpret_cast<uintptr_t>(base);
  g_exe_end = g_exe_begin + nt->OptionalHeader.SizeOfImage;
}
#else
int OnObject(dl_phdr_info* info, size_t, void* data) {
  // The first object is the program itself.
  auto* done = static_cast<bool*>(data);
  if (*done) return 1;
  *done = true;
  uintptr_t begin = UINTPTR_MAX, end = 0;
  for (int i = 0; i < info->dlpi_phnum; ++i) {
    const auto& header = info->dlpi_phdr[i];
    if (header.p_type != PT_LOAD) continue;
    begin = (std::min<uintptr_t>)(begin, info->dlpi_addr + header.p_vaddr);
    end = (std::max<uintptr_t>)(end, info->dlpi_addr + header.p_vaddr + header.p_memsz);
  }
  g_exe_begin = begin;
  g_exe_end = end;
  return 1;
}
void FindExecutable() {
  bool done = false;
  dl_iterate_phdr(OnObject, &done);
}
#endif

void BuildFunctionTables() {
  FindExecutable();
  for (const PPCFuncMapping* m = PPCFuncMappings; m->host; ++m) {
    const auto host = reinterpret_cast<uintptr_t>(m->host);
    HostFunction f{host, uint32_t(m->guest)};
    if (host >= g_exe_begin && host < g_exe_end) {
      g_guest_functions.push_back(f);
    } else {
      g_import_functions.push_back(f);
    }
  }
  auto by_host = [](const HostFunction& a, const HostFunction& b) { return a.host < b.host; };
  std::sort(g_guest_functions.begin(), g_guest_functions.end(), by_host);
  std::sort(g_import_functions.begin(), g_import_functions.end(), by_host);
}

const HostFunction* Nearest(const std::vector<HostFunction>& table, uintptr_t pc, uintptr_t reach) {
  auto it = std::upper_bound(table.begin(), table.end(), pc,
                             [](uintptr_t value, const HostFunction& f) { return value < f.host; });
  if (it == table.begin()) return nullptr;
  --it;
  return pc - it->host <= reach ? &*it : nullptr;
}

// The recompiled game function a host address is in (0: none).
uint32_t GuestOf(uintptr_t pc) {
  if (pc < g_exe_begin || pc >= g_exe_end) return 0;
  const HostFunction* f = Nearest(g_guest_functions, pc, 8u << 20);
  return f ? f->guest : 0;
}

// The kernel import (its guest thunk's address) a host address is in (0: none).
uint32_t ImportOf(uintptr_t pc) {
  const HostFunction* f = Nearest(g_import_functions, pc, 4096);
  return f ? f->guest : 0;
}

// A host address outside the game's code, for the report: module and function where the system tells.
std::string DescribeHost(uintptr_t pc) {
  char text[256];
#ifdef _WIN32
  HMODULE module = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(pc), &module)) {
    std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(pc));
    return text;
  }
  char path[MAX_PATH];
  GetModuleFileNameA(module, path, MAX_PATH);
  const char* name = std::strrchr(path, '\\') ? std::strrchr(path, '\\') + 1 : path;
  std::snprintf(text, sizeof(text), "%s+0x%llx", name,
                static_cast<unsigned long long>(pc - reinterpret_cast<uintptr_t>(module)));
  return text;
#else
  Dl_info info = {};
  if (!dladdr(reinterpret_cast<void*>(pc), &info) || !info.dli_fbase) {
    std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(pc));
    return text;
  }
  const char* path = info.dli_fname ? info.dli_fname : "?";
  const char* name = std::strrchr(path, '/') ? std::strrchr(path, '/') + 1 : path;
  std::string symbol;
  if (info.dli_sname) {
    int status = 0;
    char* demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
    symbol = status == 0 && demangled ? demangled : info.dli_sname;
    std::free(demangled);
    // The SDK's import wrappers have long template names: their argument lists go.
    if (auto paren = symbol.find('('); paren != std::string::npos && paren > 0) symbol.resize(paren);
    if (symbol.size() > 90) symbol = symbol.substr(0, 90) + "...";
  }
  std::snprintf(text, sizeof(text), "%s+0x%llx%s%s", name,
                static_cast<unsigned long long>(pc - reinterpret_cast<uintptr_t>(info.dli_fbase)),
                symbol.empty() ? "" : " ", symbol.c_str());
  return text;
#endif
}

// Whether a host address is the system's (a wait, a file read): the thread is not running the game.
bool IsSystem(uintptr_t pc) {
#ifdef _WIN32
  HMODULE module = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(pc), &module)) {
    return false;
  }
  char path[MAX_PATH];
  GetModuleFileNameA(module, path, MAX_PATH);
  const char* name = std::strrchr(path, '\\') ? std::strrchr(path, '\\') + 1 : path;
  return _stricmp(name, "ntdll.dll") == 0 || _stricmp(name, "win32u.dll") == 0 ||
         _stricmp(name, "kernelbase.dll") == 0 || _stricmp(name, "kernel32.dll") == 0;
#else
  Dl_info info = {};
  if (!dladdr(reinterpret_cast<void*>(pc), &info) || !info.dli_fname) return false;
  const char* path = info.dli_fname;
  const char* name = std::strrchr(path, '/') ? std::strrchr(path, '/') + 1 : path;
  return std::strncmp(name, "libc.so", 7) == 0 || std::strncmp(name, "libpthread", 10) == 0 ||
         std::strncmp(name, "linux-vdso", 10) == 0;
#endif
}

// ---- Sampling a thread ---------------------------------------------------------------------------------------------

#ifdef _WIN32

using NativeThread = HANDLE;

bool SampleThread(NativeThread thread, Sample& sample) {
  if (SuspendThread(thread) == DWORD(-1)) return false;
  CONTEXT context = {};
  context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
  bool ok = GetThreadContext(thread, &context) != 0;  // waits until the thread is suspended
  sample.count = 0;
  if (ok) {
    // Nothing here allocates or logs: the suspended thread may hold the heap's lock.
    for (int frame = 0; frame < kMaxFrames && context.Rip; ++frame) {
      sample.pcs[sample.count++] = uintptr_t(context.Rip);
      DWORD64 image_base = 0;
      PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
      if (!function) {
        // A leaf function: the return address is on top of the stack.
        if (!context.Rsp) break;
        context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
        context.Rsp += 8;
        continue;
      }
      void* handler_data = nullptr;
      DWORD64 establisher = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context, &handler_data, &establisher,
                       nullptr);
    }
  }
  ResumeThread(thread);
  return ok && sample.count > 0;
}

bool PrepareSampling() { return true; }

#else

using NativeThread = pthread_t;

std::atomic<int> g_armed{0};
Sample* g_target = nullptr;
sem_t g_sampled;

void OnProfileSignal(int, siginfo_t*, void* context) {
  if (!g_armed.exchange(0)) return;  // a late signal: the sampler gave up on it
  Sample& sample = *g_target;
  uintptr_t pc = 0;
#if defined(__x86_64__)
  pc = uintptr_t(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
  pc = uintptr_t(static_cast<ucontext_t*>(context)->uc_mcontext.pc);
#endif
  void* frames[kMaxFrames + 8];
  const int count = backtrace(frames, kMaxFrames + 8);
  // This handler's frames and the signal's trampoline come first: the interrupted frame is where the PC is.
  int start = -1;
  for (int i = 0; i < count; ++i) {
    const auto frame = reinterpret_cast<uintptr_t>(frames[i]);
    if (frame == pc || frame == pc + 1) {
      start = i + 1;
      break;
    }
  }
  if (start < 0) start = (std::min)(count, 3);
  sample.count = 0;
  sample.pcs[sample.count++] = pc;
  for (int i = start; i < count && sample.count < kMaxFrames; ++i) {
    sample.pcs[sample.count++] = reinterpret_cast<uintptr_t>(frames[i]);
  }
  sem_post(&g_sampled);
}

bool PrepareSampling() {
  // backtrace() loads libgcc's unwinder on its first call: not in a signal handler.
  void* frames[4];
  backtrace(frames, 4);
  sem_init(&g_sampled, 0, 0);
  struct sigaction action = {};
  action.sa_sigaction = OnProfileSignal;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  sigemptyset(&action.sa_mask);
  return sigaction(SIGPROF, &action, nullptr) == 0;
}

bool SampleThread(NativeThread thread, Sample& sample) {
  g_target = &sample;
  g_armed.store(1);
  if (pthread_kill(thread, SIGPROF) != 0) {
    g_armed.store(0);
    return false;
  }
  timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_nsec += 20 * 1000000;
  if (deadline.tv_nsec >= 1000000000) {
    deadline.tv_sec += 1;
    deadline.tv_nsec -= 1000000000;
  }
  while (sem_timedwait(&g_sampled, &deadline) != 0) {
    if (errno == EINTR) continue;
    // No answer: unless the handler has started (then it posts soon), the sample is dropped.
    if (g_armed.exchange(0)) return false;
    while (sem_wait(&g_sampled) != 0 && errno == EINTR) {
    }
    break;
  }
  return sample.count > 0;
}

#endif

// ---- The watch --------------------------------------------------------------------------------------------------------

struct SampledThread {
  rex::system::object_ref<rex::system::XThread> object;
  NativeThread native;
  std::string name;
  uint32_t id;
};

class HitchReport {
 public:
  void Start() {
    BuildFunctionTables();
    if (!PrepareSampling()) {
      REXLOG_WARN("[hitch] the sampling signal could not be set: no hitch report");
      return;
    }
    samples_.resize(kMaxSamples);
    threshold_ms_ = (std::max)(10, REXCVAR_GET(rbb_hitch_ms));
    REXLOG_INFO("[hitch] hitch report on: frames over {} ms are reported ({} game functions, {} imports)",
                threshold_ms_, g_guest_functions.size(), g_import_functions.size());
    thread_ = std::thread([this] { Run(); });
  }

  void Stop() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
  }

 private:
  using Clock = std::chrono::steady_clock;

  void Run() {
    uint32_t last_frames = native_x_renderer::GuestFrames();
    Clock::time_point last_change = Clock::now();
    bool hitching = false;
    std::unique_lock lock(mutex_);
    while (!stop_) {
      wake_.wait_for(lock, std::chrono::milliseconds(hitching ? kRoundIntervalMs : 4), [this] { return stop_; });
      if (stop_) break;
      lock.unlock();
      const Clock::time_point now = Clock::now();
      const uint32_t frames = native_x_renderer::GuestFrames();
      const double gap_ms = std::chrono::duration<double, std::milli>(now - last_change).count();
      if (frames != last_frames) {
        if (hitching) {
          Report(gap_ms, frames - last_frames);
          hitching = false;
        }
        last_frames = frames;
        last_change = now;
      } else if (!hitching && frames > 0 && gap_ms >= threshold_ms_ && reports_ < kMaxReports) {
        hitching = BeginHitch();
      }
      if (hitching && gap_ms < kMaxSampledMs) SampleRound();
      lock.lock();
    }
  }

  bool BeginHitch() {
    threads_.clear();
    sample_count_ = 0;
    rounds_ = 0;
    auto* kernel = REX_KERNEL_STATE();
    if (!kernel) return false;
    for (auto& object : kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
      if (!object || !object->is_running() || !object->thread()) continue;
      SampledThread t;
      t.native = reinterpret_cast<NativeThread>(object->thread()->native_handle());
      t.name = object->thread()->name();
      t.id = object->thread_id();
      t.object = std::move(object);
      threads_.push_back(std::move(t));
    }
    return !threads_.empty();
  }

  void SampleRound() {
    ++rounds_;
    for (size_t i = 0; i < threads_.size() && sample_count_ < samples_.size(); ++i) {
      if (!threads_[i].object->is_running()) continue;
      Sample& sample = samples_[sample_count_];
      sample.thread = uint16_t(i);
      sample.count = 0;
      if (SampleThread(threads_[i].native, sample)) ++sample_count_;
    }
  }

  struct Counted {
    uint64_t key;
    int count;
  };
  static std::vector<Counted> Top(const std::unordered_map<uint64_t, int>& counts, size_t n) {
    std::vector<Counted> list;
    list.reserve(counts.size());
    for (const auto& [key, count] : counts) list.push_back({key, count});
    std::sort(list.begin(), list.end(), [](const Counted& a, const Counted& b) {
      return a.count != b.count ? a.count > b.count : a.key < b.key;
    });
    if (list.size() > n) list.resize(n);
    return list;
  }

  void Report(double gap_ms, uint32_t frames) {
    ++reports_;
    REXLOG_INFO("[hitch] #{}: no frame for {:.0f} ms ({} rounds, {} samples over {} threads{})", reports_, gap_ms,
                rounds_, sample_count_, threads_.size(),
                gap_ms >= kMaxSampledMs ? ", the first 8 s sampled" : "");
    (void)frames;
    std::unordered_map<uintptr_t, bool> system_cache;
    auto is_system = [&](uintptr_t pc) {
      auto [it, added] = system_cache.try_emplace(pc, false);
      if (added) it->second = IsSystem(pc);
      return it->second;
    };
    for (size_t t = 0; t < threads_.size(); ++t) {
      int total = 0, waiting = 0;
      std::unordered_map<uint64_t, int> self, inclusive, stacks, leaves;
      std::map<uint64_t, std::vector<uint32_t>> stack_frames;
      for (size_t s = 0; s < sample_count_; ++s) {
        const Sample& sample = samples_[s];
        if (sample.thread != t) continue;
        ++total;
        const bool system = is_system(sample.pcs[0]);
        if (system) ++waiting;
        // The game's functions, innermost first (return addresses: the call is the byte before).
        std::vector<uint32_t> guest;
        uint32_t import = 0;
        for (int i = 0; i < sample.count; ++i) {
          const uintptr_t pc = i == 0 ? sample.pcs[i] : sample.pcs[i] - 1;
          if (uint32_t g = GuestOf(pc)) {
            if (guest.empty() || guest.back() != g) guest.push_back(g);
          } else if (guest.empty() && !import) {
            import = ImportOf(pc);
          }
        }
        if (system) continue;  // what it waited in is not the hitch's work
        const uint32_t innermost = guest.empty() ? 0 : guest.front();
        // Self: the innermost game function, and whether the time was in it or below it in the SDK (an import).
        ++self[(uint64_t(import) << 32) | innermost];
        if (guest.empty() || GuestOf(sample.pcs[0]) == 0) ++leaves[sample.pcs[0]];
        std::vector<uint32_t> seen;
        for (uint32_t g : guest) {
          if (std::find(seen.begin(), seen.end(), g) != seen.end()) continue;
          seen.push_back(g);
          ++inclusive[g];
        }
        // The stack's 12 innermost game functions.
        uint64_t hash = 1469598103934665603ull;
        std::vector<uint32_t> top(guest.begin(), guest.begin() + (std::min<size_t>)(guest.size(), 12));
        for (uint32_t g : top) hash = (hash ^ g) * 1099511628211ull;
        ++stacks[hash];
        stack_frames.try_emplace(hash, std::move(top));
      }
      const int busy = total - waiting;
      if (total == 0 || busy * 10 < total) continue;  // a thread that waited throughout
      REXLOG_INFO("[hitch]   thread {:08X} \"{}\": {} samples, {} running ({:.0f}%)", threads_[t].id, threads_[t].name,
                  total, busy, 100.0 * busy / total);
      for (const auto& c : Top(self, 12)) {
        const uint32_t g = uint32_t(c.key), import = uint32_t(c.key >> 32);
        std::string where = g ? fmt::format("sub_{:08X}", g) : std::string("(no game function)");
        if (import) where += fmt::format(" in import {:08X}", import);
        REXLOG_INFO("[hitch]     self  {:5.1f}%  {}", 100.0 * c.count / busy, where);
      }
      for (const auto& c : Top(inclusive, 16)) {
        REXLOG_INFO("[hitch]     total {:5.1f}%  sub_{:08X}", 100.0 * c.count / busy, uint32_t(c.key));
      }
      for (const auto& c : Top(leaves, 6)) {
        REXLOG_INFO("[hitch]     host  {:5.1f}%  {}", 100.0 * c.count / busy, DescribeHost(uintptr_t(c.key)));
      }
      for (const auto& c : Top(stacks, 4)) {
        std::string text;
        for (uint32_t g : stack_frames[c.key]) text += fmt::format(" {:08X}", g);
        REXLOG_INFO("[hitch]     stack {:5.1f}% (innermost first):{}", 100.0 * c.count / busy, text);
      }
    }
    threads_.clear();
  }

  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  int threshold_ms_ = 40;
  int reports_ = 0;
  int rounds_ = 0;
  std::vector<SampledThread> threads_;
  std::vector<Sample> samples_;
  size_t sample_count_ = 0;
};

HitchReport* g_report = nullptr;

}  // namespace

namespace rbb {

void StartHitchReport() {
  if (!REXCVAR_GET(rbb_hitch_report) || g_report) return;
  if (!native_x_renderer::Renders()) {
    REXLOG_WARN("[hitch] the hitch report needs NativeXRenderer (it counts the game's frames)");
    return;
  }
  g_report = new HitchReport();
  g_report->Start();
}

void StopHitchReport() {
  if (!g_report) return;
  g_report->Stop();
  delete g_report;
  g_report = nullptr;
}

}  // namespace rbb
