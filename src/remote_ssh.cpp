#include "remote_ssh.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

#include "mesh_io.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace vitro {

namespace {

std::string trimWs(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string toLowerStr(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string getHomeDir() {
#if defined(_WIN32)
  const char* p = std::getenv("USERPROFILE");
  if (p && *p) return p;
  const char* d = std::getenv("HOMEDRIVE");
  const char* h = std::getenv("HOMEPATH");
  if (d && h) return std::string(d) + h;
  return {};
#else
  const char* h = std::getenv("HOME");
  return (h && *h) ? std::string(h) : std::string();
#endif
}

std::string getRemoteHistoryFilePath() {
#if defined(__APPLE__)
  std::string h = getHomeDir();
  if (!h.empty()) {
    return (fs::path(h) / "Library" / "Application Support" / "VitroMesh" / "remote_history.json")
        .u8string();
  }
  return "vitromesh_remote_history.json";
#elif defined(_WIN32)
  const char* appData = std::getenv("APPDATA");
  if (appData && *appData) {
    return (fs::u8path(appData) / "VitroMesh" / "remote_history.json").u8string();
  }
  return "vitromesh_remote_history.json";
#else
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg && *xdg) {
    return (fs::path(xdg) / "VitroMesh" / "remote_history.json").u8string();
  }
  std::string h = getHomeDir();
  if (!h.empty()) {
    return (fs::path(h) / ".config" / "VitroMesh" / "remote_history.json").u8string();
  }
  return "vitromesh_remote_history.json";
#endif
}

fs::path getRemoteCacheDir() {
#if defined(__APPLE__)
  std::string h = getHomeDir();
  if (!h.empty()) {
    return fs::path(h) / "Library" / "Caches" / "VitroMesh" / "remote_cache";
  }
  return fs::temp_directory_path() / "VitroMesh_remote_cache";
#elif defined(_WIN32)
  const char* local = std::getenv("LOCALAPPDATA");
  if (local && *local) {
    return fs::u8path(local) / "VitroMesh" / "remote_cache";
  }
  return fs::temp_directory_path() / "VitroMesh_remote_cache";
#else
  std::string h = getHomeDir();
  if (!h.empty()) {
    return fs::path(h) / ".cache" / "VitroMesh" / "remote_cache";
  }
  return fs::temp_directory_path() / "VitroMesh_remote_cache";
#endif
}

std::string jsonEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (char c : s) {
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else out.push_back(c);
  }
  return out;
}

std::string jsonUnescape(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      char n = s[++i];
      if (n == 'n') out.push_back('\n');
      else if (n == 'r') out.push_back('\r');
      else if (n == 't') out.push_back('\t');
      else out.push_back(n);
    } else {
      out.push_back(s[i]);
    }
  }
  return out;
}

bool extractJsonStringField(const std::string& line, const std::string& key, std::string& outVal) {
  std::string needle = "\"" + key + "\":";
  size_t pos = line.find(needle);
  if (pos == std::string::npos) return false;
  size_t i = pos + needle.size();
  while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
  if (i >= line.size() || line[i] != '"') return false;
  ++i; // skip opening quote
  size_t start = i;
  while (i < line.size()) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      i += 2;
      continue;
    }
    if (line[i] == '"') {
      outVal = jsonUnescape(line.substr(start, i - start));
      return true;
    }
    ++i;
  }
  return false;
}

std::string shellSingleQuote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out.push_back(c);
  }
  out.push_back('\'');
  return out;
}

uint64_t fnv1a64(const std::string& s) {
  uint64_t h = 14695981039346656037ULL;
  for (unsigned char c : s) {
    h ^= static_cast<uint64_t>(c);
    h *= 1099511628211ULL;
  }
  return h;
}

std::string hexHash(const std::string& s) {
  char buf[20];
  std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(fnv1a64(s)));
  return buf;
}

bool isWildcardHostPattern(const std::string& token) {
  if (token.empty()) return true;
  if (token[0] == '!') return true;
  return token.find('*') != std::string::npos || token.find('?') != std::string::npos;
}

void parseSshConfigFile(const fs::path& filePath, std::vector<std::string>& hosts,
                        std::unordered_set<std::string>& seen, int depth) {
  if (depth > 4) return;
  std::ifstream in(filePath);
  if (!in) return;

  fs::path sshDir = filePath.parent_path();
  std::string line;
  while (std::getline(in, line)) {
    auto hashPos = line.find('#');
    if (hashPos != std::string::npos) line.erase(hashPos);
    line = trimWs(line);
    if (line.empty()) continue;

    // Split keyword and arguments (supporting both whitespace and '=')
    size_t sp = line.find_first_of(" \t=");
    if (sp == std::string::npos) continue;
    std::string key = toLowerStr(line.substr(0, sp));
    std::string rest = trimWs(line.substr(sp + 1));
    if (rest.empty()) continue;

    if (key == "host") {
      std::istringstream iss(rest);
      std::string tok;
      while (iss >> tok) {
        if (!isWildcardHostPattern(tok) && seen.insert(tok).second) {
          hosts.push_back(tok);
        }
      }
    } else if (key == "include") {
      std::istringstream iss(rest);
      std::string pat;
      while (iss >> pat) {
        fs::path incPath = fs::u8path(pat);
        if (!pat.empty() && pat[0] == '~') {
          std::string h = getHomeDir();
          if (!h.empty()) incPath = fs::path(h) / pat.substr(pat.size() > 1 && pat[1] == '/' ? 2 : 1);
        } else if (incPath.is_relative()) {
          incPath = sshDir / incPath;
        }
        std::error_code ec;
        if (fs::is_regular_file(incPath, ec)) {
          parseSshConfigFile(incPath, hosts, seen, depth + 1);
        } else if (pat.find('*') != std::string::npos) {
          // Simple single-level wildcard include (e.g. Include config.d/*)
          fs::path dir = incPath.parent_path();
          if (fs::is_directory(dir, ec)) {
            std::vector<fs::path> entries;
            for (const auto& e : fs::directory_iterator(dir, ec)) {
              if (e.is_regular_file(ec)) entries.push_back(e.path());
            }
            std::sort(entries.begin(), entries.end());
            for (const auto& ep : entries) {
              parseSshConfigFile(ep, hosts, seen, depth + 1);
            }
          }
        }
      }
    }
  }
}

struct ProcessResult {
  int exitCode = -1;
  std::string stdoutData;
  std::string stderrData;
  bool cancelled = false;
};

#if !defined(_WIN32)
ProcessResult runSshProcessUnix(const std::vector<std::string>& args,
                                const std::function<void(const char*, size_t)>& onStdoutChunk,
                                const std::atomic<bool>* cancelFlag) {
  ProcessResult res;
  int outPipe[2] = {-1, -1};
  int errPipe[2] = {-1, -1};
  if (pipe(outPipe) != 0 || pipe(errPipe) != 0) {
    res.stderrData = "Failed to create OS pipe";
    if (outPipe[0] >= 0) { close(outPipe[0]); close(outPipe[1]); }
    if (errPipe[0] >= 0) { close(errPipe[0]); close(errPipe[1]); }
    return res;
  }

  pid_t pid = fork();
  if (pid < 0) {
    res.stderrData = "Failed to fork ssh process";
    close(outPipe[0]); close(outPipe[1]);
    close(errPipe[0]); close(errPipe[1]);
    return res;
  }

  if (pid == 0) {
    // Child process: redirect stdin to /dev/null, stdout/stderr to pipes
    int devNull = open("/dev/null", O_RDONLY);
    if (devNull >= 0) {
      dup2(devNull, STDIN_FILENO);
      close(devNull);
    }
    dup2(outPipe[1], STDOUT_FILENO);
    dup2(errPipe[1], STDERR_FILENO);
    close(outPipe[0]); close(outPipe[1]);
    close(errPipe[0]); close(errPipe[1]);

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    _exit(127);
  }

  // Parent process: close write ends
  close(outPipe[1]);
  close(errPipe[1]);

  // Set non-blocking on stderr so reading stdout never deadlocks on full stderr buffer
  fcntl(errPipe[0], F_SETFL, O_NONBLOCK);
  fcntl(outPipe[0], F_SETFL, O_NONBLOCK);

  char buf[65536];
  bool outOpen = true;
  bool errOpen = true;
  while (outOpen || errOpen) {
    if (cancelFlag && cancelFlag->load()) {
      kill(pid, SIGTERM);
      res.cancelled = true;
      break;
    }

    fd_set rfds;
    FD_ZERO(&rfds);
    int maxfd = -1;
    if (outOpen) { FD_SET(outPipe[0], &rfds); maxfd = std::max(maxfd, outPipe[0]); }
    if (errOpen) { FD_SET(errPipe[0], &rfds); maxfd = std::max(maxfd, errPipe[0]); }

    timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 50000; // 50ms poll for responsive cancel
    int sel = select(maxfd + 1, &rfds, nullptr, nullptr, &tv);
    if (sel < 0) continue;

    if (outOpen && FD_ISSET(outPipe[0], &rfds)) {
      ssize_t n = read(outPipe[0], buf, sizeof(buf));
      if (n > 0) {
        if (onStdoutChunk) onStdoutChunk(buf, static_cast<size_t>(n));
        else res.stdoutData.append(buf, static_cast<size_t>(n));
      } else if (n == 0) {
        outOpen = false;
      }
    }
    if (errOpen && FD_ISSET(errPipe[0], &rfds)) {
      ssize_t n = read(errPipe[0], buf, sizeof(buf));
      if (n > 0) {
        res.stderrData.append(buf, static_cast<size_t>(n));
      } else if (n == 0) {
        errOpen = false;
      }
    }
  }

  close(outPipe[0]);
  close(errPipe[0]);

  int status = 0;
  waitpid(pid, &status, 0);
  if (WIFEXITED(status)) res.exitCode = WEXITSTATUS(status);
  else res.exitCode = -1;
  return res;
}
#else
std::string quoteWindowsArg(const std::string& arg) {
  if (arg.empty()) return "\"\"";
  bool needQuote = arg.find_first_of(" \t\"") != std::string::npos;
  if (!needQuote) return arg;
  std::string out = "\"";
  for (size_t i = 0; i < arg.size(); ++i) {
    size_t bs = 0;
    while (i < arg.size() && arg[i] == '\\') { ++bs; ++i; }
    if (i == arg.size()) {
      out.append(bs * 2, '\\');
      break;
    } else if (arg[i] == '"') {
      out.append(bs * 2 + 1, '\\');
      out.push_back('"');
    } else {
      out.append(bs, '\\');
      out.push_back(arg[i]);
    }
  }
  out.push_back('"');
  return out;
}

ProcessResult runSshProcessWin(const std::vector<std::string>& args,
                               const std::function<void(const char*, size_t)>& onStdoutChunk,
                               const std::atomic<bool>* cancelFlag) {
  ProcessResult res;
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;

  HANDLE outRd = nullptr, outWr = nullptr;
  HANDLE errRd = nullptr, errWr = nullptr;
  if (!CreatePipe(&outRd, &outWr, &sa, 0) || !CreatePipe(&errRd, &errWr, &sa, 0)) {
    res.stderrData = "Failed to create Windows pipe";
    return res;
  }
  SetHandleInformation(outRd, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(errRd, HANDLE_FLAG_INHERIT, 0);

  std::string cmdLine;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) cmdLine.push_back(' ');
    cmdLine += quoteWindowsArg(args[i]);
  }
  int wlen = MultiByteToWideChar(CP_UTF8, 0, cmdLine.c_str(), -1, nullptr, 0);
  std::wstring wCmd(wlen, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, cmdLine.c_str(), -1, wCmd.data(), wlen);

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = outWr;
  si.hStdError = errWr;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, wCmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                      nullptr, &si, &pi)) {
    CloseHandle(outRd); CloseHandle(outWr);
    CloseHandle(errRd); CloseHandle(errWr);
    res.stderrData = "Failed to launch ssh.exe";
    return res;
  }
  CloseHandle(outWr);
  CloseHandle(errWr);

  std::thread errThread([&]() {
    char eb[4096];
    DWORD n = 0;
    while (ReadFile(errRd, eb, sizeof(eb), &n, nullptr) && n > 0) {
      res.stderrData.append(eb, n);
    }
  });

  char buf[65536];
  DWORD nRead = 0;
  while (true) {
    if (cancelFlag && cancelFlag->load()) {
      TerminateProcess(pi.hProcess, 1);
      res.cancelled = true;
      break;
    }
    DWORD avail = 0;
    if (PeekNamedPipe(outRd, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
      if (ReadFile(outRd, buf, sizeof(buf), &nRead, nullptr) && nRead > 0) {
        if (onStdoutChunk) onStdoutChunk(buf, nRead);
        else res.stdoutData.append(buf, nRead);
      }
    } else {
      DWORD wait = WaitForSingleObject(pi.hProcess, 25);
      if (wait == WAIT_OBJECT_0) {
        while (PeekNamedPipe(outRd, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
          if (ReadFile(outRd, buf, sizeof(buf), &nRead, nullptr) && nRead > 0) {
            if (onStdoutChunk) onStdoutChunk(buf, nRead);
            else res.stdoutData.append(buf, nRead);
          }
        }
        break;
      }
    }
  }

  WaitForSingleObject(pi.hProcess, 5000);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  res.exitCode = static_cast<int>(code);

  CloseHandle(outRd);
  CloseHandle(errRd);
  if (errThread.joinable()) errThread.join();
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return res;
}
#endif

ProcessResult runSshProcess(const std::vector<std::string>& args,
                            const std::function<void(const char*, size_t)>& onStdoutChunk = nullptr,
                            const std::atomic<bool>* cancelFlag = nullptr) {
#if defined(_WIN32)
  return runSshProcessWin(args, onStdoutChunk, cancelFlag);
#else
  return runSshProcessUnix(args, onStdoutChunk, cancelFlag);
#endif
}

std::vector<std::string> buildBaseSshArgs(const std::string& controlDir, bool compress) {
  std::vector<std::string> args;
#if defined(__APPLE__)
  args.push_back("/usr/bin/ssh");
#elif defined(_WIN32)
  args.push_back("ssh.exe");
#else
  args.push_back("ssh");
#endif
  if (compress) args.push_back("-C");
  args.push_back("-o"); args.push_back("BatchMode=yes");
  args.push_back("-o"); args.push_back("ConnectTimeout=8");
  args.push_back("-o"); args.push_back("ServerAliveInterval=15");
  args.push_back("-o"); args.push_back("ServerAliveCountMax=2");
#if !defined(_WIN32)
  if (!controlDir.empty()) {
    args.push_back("-o"); args.push_back("ControlMaster=auto");
    args.push_back("-o"); args.push_back("ControlPersist=300");
    args.push_back("-o"); args.push_back("ControlPath=" + controlDir + "/%C");
  }
#else
  (void)controlDir;
#endif
  return args;
}

std::string buildSingleLevelListCommand(const std::string& remotePath) {
  // Strictly single-level directory listing (NEVER recursive!).
  // Uses python3 when available (handles ~, symlinks, exact bytes & mtime cleanly),
  // falling back to POSIX sh + ls if python3 is unavailable.
  std::string pathArg = remotePath.empty() ? "~" : remotePath;
  std::string qPath = shellSingleQuote(pathArg);
  return "if command -v python3 >/dev/null 2>&1; then "
         "python3 -c '\n"
         "import os, sys, stat\n"
         "p = os.path.realpath(os.path.expanduser(sys.argv[1]))\n"
         "print(\"DIR\\t\" + p)\n"
         "for e in sorted(os.scandir(p), key=lambda x: x.name.lower()):\n"
         "    try:\n"
         "        st = e.stat(follow_symlinks=True)\n"
         "        if stat.S_ISDIR(st.st_mode):\n"
         "            print(\"D\\t\" + e.name)\n"
         "        elif stat.S_ISREG(st.st_mode):\n"
         "            print(\"F\\t%d\\t%d\\t%s\" % (st.st_size, int(st.st_mtime), e.name))\n"
         "    except OSError:\n"
         "        pass\n"
         "' " +
         qPath +
         "; else "
         "p=" +
         qPath +
         "; [ \"$p\" = \"~\" ] && p=\"$HOME\"; cd -- \"$p\" && printf 'DIR\\t%s\\n' \"$(pwd -P)\" && "
         "ls -1Ap | while IFS= read -r n; do "
         "case \"$n\" in */) printf 'D\\t%s\\n' \"${n%/}\" ;; "
         "*) printf 'F\\t0\\t0\\t%s\\n' \"$n\" ;; esac; done; fi";
}

} // namespace

std::vector<std::string> parseSshConfigHosts() {
  std::vector<std::string> hosts;
  std::unordered_set<std::string> seen;
  std::string home = getHomeDir();
  if (home.empty()) return hosts;
  fs::path cfgPath = fs::path(home) / ".ssh" / "config";
  parseSshConfigFile(cfgPath, hosts, seen, 0);
  return hosts;
}

std::vector<RemoteHostRecord> loadRemoteHostHistoryFromFile(
    const std::string& filePath, const std::vector<std::string>& sshHosts) {
  // Parse persisted JSON (line-based structured format written by saveRemoteHostHistoryToFile)
  std::unordered_map<std::string, RemoteHostRecord> saved;
  std::vector<std::string> savedOrder;
  {
    std::ifstream in(fs::u8path(filePath));
    std::string line;
    RemoteHostRecord cur;
    bool inHost = false;
    while (std::getline(in, line)) {
      std::string t = trimWs(line);
      std::string val;
      if (extractJsonStringField(t, "host", val)) {
        if (inHost && !cur.name.empty()) {
          saved[cur.name] = cur;
          savedOrder.push_back(cur.name);
        }
        cur = RemoteHostRecord{};
        inHost = true;
        cur.name = val;
      } else if (inHost && t.find("\"expanded\":") != std::string::npos) {
        cur.expanded = (t.find("true") != std::string::npos);
      } else if (inHost && t.find("\"custom\":") != std::string::npos) {
        cur.fromSshConfig = (t.find("true") == std::string::npos);
      } else if (inHost && extractJsonStringField(t, "folder", val)) {
        if (!val.empty()) {
          if (std::find(cur.recentFolders.begin(), cur.recentFolders.end(), val) ==
              cur.recentFolders.end()) {
            cur.recentFolders.push_back(val);
          }
        }
      }
    }
    if (inHost && !cur.name.empty()) {
      saved[cur.name] = cur;
      savedOrder.push_back(cur.name);
    }
  }

  std::vector<RemoteHostRecord> out;
  std::unordered_set<std::string> emitted;

  // 1. All ~/.ssh/config hosts in config order (preserving saved folders & expanded state)
  for (const auto& h : sshHosts) {
    RemoteHostRecord rec;
    rec.name = h;
    rec.fromSshConfig = true;
    auto it = saved.find(h);
    if (it != saved.end()) {
      rec.expanded = it->second.expanded;
      rec.recentFolders = it->second.recentFolders;
    } else {
      rec.expanded = false;
    }
    out.push_back(std::move(rec));
    emitted.insert(h);
  }

  // 2. Any user-added custom hosts (not in ~/.ssh/config)
  for (const auto& h : savedOrder) {
    if (emitted.count(h)) continue;
    auto it = saved.find(h);
    if (it != saved.end() && !it->second.fromSshConfig) {
      out.push_back(it->second);
      emitted.insert(h);
    }
  }
  return out;
}

std::vector<RemoteHostRecord> loadRemoteHostHistory() {
  return loadRemoteHostHistoryFromFile(getRemoteHistoryFilePath(), parseSshConfigHosts());
}

bool saveRemoteHostHistoryToFile(const std::string& filePath,
                                 const std::vector<RemoteHostRecord>& hosts) {
  try {
    fs::path p = fs::u8path(filePath);
    if (p.has_parent_path()) {
      std::error_code ec;
      fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "{\n  \"hosts\": [\n";
    for (size_t i = 0; i < hosts.size(); ++i) {
      const auto& h = hosts[i];
      out << "    {\n"
          << "      \"host\": \"" << jsonEscape(h.name) << "\",\n"
          << "      \"expanded\": " << (h.expanded ? "true" : "false") << ",\n"
          << "      \"custom\": " << (!h.fromSshConfig ? "true" : "false") << ",\n"
          << "      \"folders\": [\n";
      for (size_t j = 0; j < h.recentFolders.size(); ++j) {
        out << "        { \"folder\": \"" << jsonEscape(h.recentFolders[j]) << "\" }"
            << (j + 1 < h.recentFolders.size() ? "," : "") << "\n";
      }
      out << "      ]\n    }" << (i + 1 < hosts.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return out.good();
  } catch (...) {
    return false;
  }
}

bool saveRemoteHostHistory(const std::vector<RemoteHostRecord>& hosts) {
  return saveRemoteHostHistoryToFile(getRemoteHistoryFilePath(), hosts);
}

std::string normalizeRemoteDirKey(const std::string& dir) {
  std::string d = trimWs(dir);
  if (d.empty()) return "~";
  while (d.size() > 1 && d.back() == '/') d.pop_back();
  return d;
}

std::string joinRemotePath(const std::string& base, const std::string& child) {
  if (base.empty() || base == "~") return "~/" + child;
  if (base.back() == '/') return base + child;
  return base + "/" + child;
}

RemotePathSplit splitRemotePathForCompletion(const std::string& rawInput) {
  RemotePathSplit res;
  std::string s = trimWs(rawInput);
  if (s.empty() || s == "~" || s == "~/") {
    res.parentDir = "~";
    res.joinBase = "~";
    res.prefix = "";
    return res;
  }
  if (s == "/") {
    res.parentDir = "/";
    res.joinBase = "/";
    res.prefix = "";
    return res;
  }
  auto slash = s.rfind('/');
  if (slash == std::string::npos) {
    res.parentDir = "~";
    res.joinBase = "~";
    res.prefix = s;
    return res;
  }
  if (slash == 0) {
    res.parentDir = "/";
    res.joinBase = "/";
    res.prefix = s.substr(1);
    return res;
  }
  res.parentDir = normalizeRemoteDirKey(s.substr(0, slash));
  res.joinBase = res.parentDir;
  res.prefix = s.substr(slash + 1);
  return res;
}

RemoteCompletionOutcome computeRemotePathCompletion(const RemotePathSplit& split,
                                                    const std::vector<std::string>& subdirs) {
  RemoteCompletionOutcome out;
  const bool allowHidden = !split.prefix.empty() && split.prefix[0] == '.';

  // 1. Exact case-sensitive prefix match first
  for (const auto& d : subdirs) {
    if (d.empty()) continue;
    if (!allowHidden && d[0] == '.') continue;
    if (split.prefix.empty() || d.rfind(split.prefix, 0) == 0) {
      out.matches.push_back(d);
    }
  }

  // 2. Fallback to case-insensitive prefix match if zero exact matches
  if (out.matches.empty() && !split.prefix.empty()) {
    std::string pLow = toLowerStr(split.prefix);
    for (const auto& d : subdirs) {
      if (d.empty()) continue;
      if (!allowHidden && d[0] == '.') continue;
      if (toLowerStr(d).rfind(pLow, 0) == 0) {
        out.matches.push_back(d);
      }
    }
  }

  if (out.matches.empty()) {
    return out;
  }

  if (out.matches.size() == 1) {
    out.exactSingle = true;
    out.completedPath = joinRemotePath(split.joinBase, out.matches[0]) + "/";
    return out;
  }

  // Multiple matches: compute longest common prefix (LCP)
  std::string lcp = out.matches[0];
  for (size_t i = 1; i < out.matches.size(); ++i) {
    size_t k = 0;
    size_t lim = std::min(lcp.size(), out.matches[i].size());
    while (k < lim && lcp[k] == out.matches[i][k]) ++k;
    lcp.resize(k);
    if (lcp.empty()) break;
  }

  if (lcp.size() > split.prefix.size()) {
    out.completedPath = joinRemotePath(split.joinBase, lcp);
  } else if (!split.prefix.empty() && lcp.size() == split.prefix.size() && lcp != split.prefix) {
    // Case-corrected common prefix (e.g. "work" -> "Work")
    out.completedPath = joinRemotePath(split.joinBase, lcp);
  }
  return out;
}

std::string remoteBasename(const std::string& path) {
  if (path.empty()) return "~";
  std::string p = path;
  while (p.size() > 1 && p.back() == '/') p.pop_back();
  if (p == "/") return "/";
  auto slash = p.rfind('/');
  return (slash == std::string::npos) ? p : p.substr(slash + 1);
}

std::string remoteParentDir(const std::string& path) {
  if (path.empty() || path == "/" || path == "~") return path.empty() ? "~" : path;
  std::string p = path;
  while (p.size() > 1 && p.back() == '/') p.pop_back();
  auto slash = p.rfind('/');
  if (slash == std::string::npos) return ".";
  if (slash == 0) return "/";
  return p.substr(0, slash);
}

std::string formatByteSize(uint64_t bytes) {
  char buf[32];
  if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.1fG", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= 1024ULL * 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.1fM", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else if (bytes >= 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.0fK", static_cast<double>(bytes) / 1024.0);
  } else {
    std::snprintf(buf, sizeof(buf), "%lluB", static_cast<unsigned long long>(bytes));
  }
  return buf;
}

RemoteSshClient::RemoteSshClient() {
#if !defined(_WIN32)
  // macOS sockaddr_un.sun_path is limited to 104 bytes; fs::temp_directory_path() (/var/folders/...)
  // plus OpenSSH's 40-char %C hash exceeds 104 bytes! Always use short /tmp/vm_<pid> instead.
  std::error_code ec;
  fs::path cdir = fs::path("/tmp") / ("vm_" + std::to_string(getpid()));
  fs::create_directories(cdir, ec);
  chmod(cdir.c_str(), 0700);
  controlDir_ = cdir.u8string();
#endif
}

RemoteSshClient::~RemoteSshClient() {
  cancelDownload(0);
  std::vector<std::thread> toJoin;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    toJoin.swap(workers_);
  }
  for (auto& t : toJoin) {
    if (t.joinable()) t.join();
  }
#if !defined(_WIN32)
  if (!controlDir_.empty()) {
    std::error_code ec;
    fs::remove_all(fs::u8path(controlDir_), ec);
  }
#endif
}

void RemoteSshClient::reapFinishedWorkersLocked() {
  // Keep vector bounded by detaching completed work isn't needed if we join on shutdown;
  // for long sessions, detach threads once finished? Safer: keep up to 64 and join oldest if needed.
}

uint64_t RemoteSshClient::requestListFolder(const std::string& host, const std::string& remotePath,
                                            int requestTag) {
  uint64_t taskId = nextTaskId_.fetch_add(1);
  activeListings_.fetch_add(1);
  std::string ctrlDir = controlDir_;

  std::lock_guard<std::mutex> lk(mutex_);
  workers_.emplace_back([this, taskId, requestTag, host, remotePath, ctrlDir]() {
    RemoteDirListing out;
    out.host = host;
    out.requestedPath = remotePath;

    auto args = buildBaseSshArgs(ctrlDir, false);
    args.push_back(host);
    args.push_back(buildSingleLevelListCommand(remotePath));

    ProcessResult pr = runSshProcess(args);
    if (pr.exitCode == 0) {
      std::istringstream iss(pr.stdoutData);
      std::string line;
      while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("DIR\t", 0) == 0) {
          out.resolvedPath = line.substr(4);
        } else if (line.rfind("D\t", 0) == 0) {
          std::string dname = line.substr(2);
          if (!dname.empty() && dname != "." && dname != "..") {
            out.subdirs.push_back(dname);
          }
        } else if (line.rfind("F\t", 0) == 0) {
          // Format: F\t<size>\t<mtime>\t<name>
          size_t t1 = line.find('\t', 2);
          size_t t2 = (t1 != std::string::npos) ? line.find('\t', t1 + 1) : std::string::npos;
          if (t1 != std::string::npos && t2 != std::string::npos) {
            std::string fname = line.substr(t2 + 1);
            if (isSupportedMeshFile(fname)) {
              RemoteFileEntry fe;
              fe.name = fname;
              std::string baseDir = out.resolvedPath.empty() ? remotePath : out.resolvedPath;
              if (!baseDir.empty() && baseDir.back() == '/') fe.fullPath = baseDir + fname;
              else fe.fullPath = baseDir + "/" + fname;
              try {
                fe.sizeBytes = std::stoull(line.substr(2, t1 - 2));
                fe.mtimeSec = std::stoll(line.substr(t1 + 1, t2 - t1 - 1));
              } catch (...) {
              }
              out.files.push_back(std::move(fe));
            }
          }
        }
      }
      if (out.resolvedPath.empty()) out.resolvedPath = remotePath;
      out.ok = true;
    } else {
      std::string err = trimWs(pr.stderrData);
      if (err.empty()) err = "SSH exited with code " + std::to_string(pr.exitCode);
      // Keep first 2 meaningful lines for compact UI display
      auto nl = err.find('\n');
      if (nl != std::string::npos) {
        auto nl2 = err.find('\n', nl + 1);
        if (nl2 != std::string::npos) err.erase(nl2);
      }
      out.error = err;
    }

    {
      std::lock_guard<std::mutex> lock(mutex_);
      completedListings_.push_back({taskId, requestTag, std::move(out)});
    }
    activeListings_.fetch_sub(1);
  });

  return taskId;
}

uint64_t RemoteSshClient::requestDownloadFile(const std::string& host,
                                              const std::string& remotePath,
                                              uint64_t expectedSize, int64_t expectedMtime) {
  uint64_t taskId = nextTaskId_.fetch_add(1);
  auto state = std::make_shared<DownloadState>();
  state->totalBytes = expectedSize;
  std::string ctrlDir = controlDir_;

  std::lock_guard<std::mutex> lk(mutex_);
  activeDownloads_[taskId] = state;

  workers_.emplace_back([this, taskId, state, host, remotePath, expectedSize, expectedMtime,
                         ctrlDir]() {
    RemoteDownloadResult res;
    res.host = host;
    res.remotePath = remotePath;

    std::error_code ec;
    fs::path cacheDir = getRemoteCacheDir();
    fs::create_directories(cacheDir, ec);

    std::string key = hexHash(host + ":" + remotePath);
    std::string baseName = remoteBasename(remotePath);
    fs::path cacheFile = cacheDir / (key + "_" + baseName);
    fs::path metaFile = cacheDir / (key + ".meta");
    fs::path partFile = cacheDir / (key + "_" + std::to_string(taskId) + ".part");

    // 1. Check local cache hit (size + mtime match)
    if (expectedSize > 0 && expectedMtime > 0 && fs::is_regular_file(cacheFile, ec) &&
        fs::is_regular_file(metaFile, ec)) {
      std::ifstream min(metaFile);
      uint64_t cSize = 0;
      int64_t cMtime = 0;
      if ((min >> cSize >> cMtime) && cSize == expectedSize && cMtime == expectedMtime &&
          fs::file_size(cacheFile, ec) == expectedSize) {
        res.ok = true;
        res.fromCache = true;
        res.localCachePath = cacheFile.u8string();
        std::lock_guard<std::mutex> lock(mutex_);
        activeDownloads_.erase(taskId);
        completedDownloads_.push_back({taskId, std::move(res)});
        return;
      }
    }

    // 2. Stream via compressed OpenSSH (`ssh -C host "cat -- '<path>'"`)
    std::ofstream fout(partFile, std::ios::binary | std::ios::trunc);
    if (!fout) {
      res.error = "Failed to open local cache file for writing";
    } else {
      auto args = buildBaseSshArgs(ctrlDir, true);
      args.push_back(host);
      args.push_back("cat -- " + shellSingleQuote(remotePath));

      ProcessResult pr = runSshProcess(
          args,
          [&](const char* data, size_t len) {
            fout.write(data, static_cast<std::streamsize>(len));
            state->bytesDone.fetch_add(len);
          },
          &state->cancel);
      fout.close();

      if (pr.cancelled) {
        fs::remove(partFile, ec);
        res.cancelled = true;
      } else if (pr.exitCode == 0 && fs::is_regular_file(partFile, ec)) {
        fs::rename(partFile, cacheFile, ec);
        if (ec) {
          fs::copy_file(partFile, cacheFile, fs::copy_options::overwrite_existing, ec);
          fs::remove(partFile, ec);
        }
        if (!ec) {
          uint64_t finalSz = fs::file_size(cacheFile, ec);
          std::ofstream mout(metaFile, std::ios::trunc);
          if (mout) mout << finalSz << " " << expectedMtime << "\n";
          res.ok = true;
          res.localCachePath = cacheFile.u8string();
        } else {
          res.error = "Failed to finalize cached mesh file";
        }
      } else {
        fs::remove(partFile, ec);
        std::string err = trimWs(pr.stderrData);
        res.error = err.empty() ? ("SSH download failed (exit " + std::to_string(pr.exitCode) + ")")
                                : err;
      }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    activeDownloads_.erase(taskId);
    completedDownloads_.push_back({taskId, std::move(res)});
  });

  return taskId;
}

void RemoteSshClient::cancelDownload(uint64_t taskId) {
  std::lock_guard<std::mutex> lk(mutex_);
  if (taskId == 0) {
    for (auto& kv : activeDownloads_) kv.second->cancel.store(true);
  } else {
    auto it = activeDownloads_.find(taskId);
    if (it != activeDownloads_.end()) it->second->cancel.store(true);
  }
}

float RemoteSshClient::getDownloadProgress(uint64_t taskId) const {
  std::lock_guard<std::mutex> lk(mutex_);
  auto it = activeDownloads_.find(taskId);
  if (it == activeDownloads_.end()) return -1.0f;
  uint64_t done = it->second->bytesDone.load();
  if (it->second->totalBytes == 0) return 0.35f; // indeterminate
  return std::clamp(static_cast<float>(done) / static_cast<float>(it->second->totalBytes), 0.0f,
                    0.99f);
}

bool RemoteSshClient::hasActiveListings() const { return activeListings_.load() > 0; }

bool RemoteSshClient::hasActiveDownloads() const {
  std::lock_guard<std::mutex> lk(mutex_);
  return !activeDownloads_.empty();
}

std::vector<RemoteSshClient::CompletedListing> RemoteSshClient::pollListings() {
  std::vector<CompletedListing> out;
  std::lock_guard<std::mutex> lk(mutex_);
  out.swap(completedListings_);
  return out;
}

std::vector<RemoteSshClient::CompletedDownload> RemoteSshClient::pollDownloads() {
  std::vector<CompletedDownload> out;
  std::lock_guard<std::mutex> lk(mutex_);
  out.swap(completedDownloads_);
  return out;
}

} // namespace vitro
