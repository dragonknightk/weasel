#pragma once

#include <Windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <mutex>
#include <string>

namespace weasel_probe {

inline bool Enabled() {
  static bool enabled = []() {
    wchar_t value[16] = {0};
    DWORD n = GetEnvironmentVariableW(L"WEASEL_PROBE", value, 16);
    return !(n > 0 && value[0] == L'0');
  }();
  return enabled;
}

inline long long NowUs() {
  LARGE_INTEGER freq;
  LARGE_INTEGER counter;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&counter);
  return static_cast<long long>((counter.QuadPart * 1000000LL) / freq.QuadPart);
}

inline unsigned long long WallFileTime() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER value;
  value.LowPart = ft.dwLowDateTime;
  value.HighPart = ft.dwHighDateTime;
  return value.QuadPart;
}

inline unsigned long long NextSeq() {
  static std::atomic<unsigned long long> seq{1};
  return seq.fetch_add(1, std::memory_order_relaxed);
}

inline std::string Format(const char* fmt, ...) {
  char buffer[768];
  va_list args;
  va_start(args, fmt);
  int written = std::vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  if (written <= 0) {
    return std::string();
  }
  if (static_cast<size_t>(written) < sizeof(buffer)) {
    return std::string(buffer, static_cast<size_t>(written));
  }
  return std::string(buffer, sizeof(buffer) - 1);
}

inline HANDLE OpenLogFile() {
  if (!Enabled()) {
    return INVALID_HANDLE_VALUE;
  }

  wchar_t temp_path[MAX_PATH] = {0};
  DWORD temp_len = GetTempPathW(MAX_PATH, temp_path);
  if (temp_len == 0 || temp_len >= MAX_PATH) {
    return INVALID_HANDLE_VALUE;
  }

  std::wstring dir(temp_path);
  if (!dir.empty() && dir.back() != L'\\') {
    dir.push_back(L'\\');
  }
  dir += L"rime.weasel";
  CreateDirectoryW(dir.c_str(), nullptr);

  wchar_t file_path[MAX_PATH] = {0};
  std::swprintf(file_path, MAX_PATH, L"%ls\\weasel-probe-%lu.jsonl",
                dir.c_str(), GetCurrentProcessId());

  HANDLE handle = CreateFileW(file_path, GENERIC_WRITE,
                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                     nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle != INVALID_HANDLE_VALUE) {
    LARGE_INTEGER end = {};
    SetFilePointerEx(handle, end, nullptr, FILE_END);
  }
  return handle;
}

inline HANDLE LogFile() {
  static HANDLE handle = OpenLogFile();
  return handle;
}

inline std::mutex& LogMutex() {
  static std::mutex mutex;
  return mutex;
}

inline void Log(const char* event,
                const char* stage,
                const std::string& fields = std::string()) {
  if (!Enabled()) {
    return;
  }
  HANDLE handle = LogFile();
  if (handle == INVALID_HANDLE_VALUE) {
    return;
  }

  std::string line;
  line.reserve(256 + fields.size());
  line += "{\"wall_filetime\":";
  line += std::to_string(WallFileTime());
  line += ",\"qpc_us\":";
  line += std::to_string(NowUs());
  line += ",\"pid\":";
  line += std::to_string(GetCurrentProcessId());
  line += ",\"tid\":";
  line += std::to_string(GetCurrentThreadId());
  line += ",\"event\":\"";
  line += event;
  line += "\",\"stage\":\"";
  line += stage;
  line += "\"";
  line += fields;
  line += "}\n";

  std::lock_guard<std::mutex> guard(LogMutex());
  DWORD written = 0;
  WriteFile(handle, line.data(), static_cast<DWORD>(line.size()), &written,
            nullptr);
}

class Scope {
 public:
  Scope(const char* stage, const std::string& fields = std::string())
      : stage_(stage), fields_(fields), seq_(NextSeq()), start_us_(NowUs()) {
    if (Enabled()) {
      fields_ += Format(",\"seq\":%llu", seq_);
    }
  }

  ~Scope() {
    if (finished_) {
      return;
    }
    Finish();
  }

  void Add(const std::string& fields) {
    fields_ += fields;
  }

  void Finish(const std::string& fields = std::string()) {
    if (finished_) {
      return;
    }
    finished_ = true;
    long long duration_us = NowUs() - start_us_;
    Log("scope", stage_,
        fields_ + fields + Format(",\"duration_us\":%lld", duration_us));
  }

 private:
  const char* stage_;
  std::string fields_;
  unsigned long long seq_;
  long long start_us_;
  bool finished_ = false;
};

inline void Instant(const char* stage,
                    const std::string& fields = std::string()) {
  Log("instant", stage, fields);
}

}  // namespace weasel_probe
