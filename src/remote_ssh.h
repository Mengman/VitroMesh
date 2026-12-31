#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace vitro {

struct RemoteFileEntry {
  std::string name;
  std::string fullPath;
  uint64_t sizeBytes = 0;
  int64_t mtimeSec = 0;
};

struct RemoteDirListing {
  bool ok = false;
  std::string host;
  std::string requestedPath;
  std::string resolvedPath;
  std::vector<std::string> subdirs;
  std::vector<RemoteFileEntry> files;
  std::string error;
};

struct RemoteDownloadResult {
  bool ok = false;
  bool cancelled = false;
  bool fromCache = false;
  std::string host;
  std::string remotePath;
  std::string localCachePath;
  std::string error;
};

struct RemoteHostRecord {
  std::string name;
  bool fromSshConfig = true;
  bool expanded = false;
  std::vector<std::string> recentFolders;
};

// Parses ~/.ssh/config (including simple Include directives) and returns non-wildcard Host aliases.
std::vector<std::string> parseSshConfigHosts();

// Loads & merges persisted remote host history with current ~/.ssh/config hosts.
std::vector<RemoteHostRecord> loadRemoteHostHistory();

// Silently persists host fold states, custom hosts, and recent folder bookmarks.
bool saveRemoteHostHistory(const std::vector<RemoteHostRecord>& hosts);

// Explicit-path variants for deterministic automated tests without touching user state.
std::vector<RemoteHostRecord> loadRemoteHostHistoryFromFile(
    const std::string& filePath, const std::vector<std::string>& sshHosts);
bool saveRemoteHostHistoryToFile(const std::string& filePath,
                                 const std::vector<RemoteHostRecord>& hosts);

// Splits a remote path typed by the user into (parentDir to list, joinBase to keep, name prefix).
struct RemotePathSplit {
  std::string parentDir;
  std::string joinBase;
  std::string prefix;
};
RemotePathSplit splitRemotePathForCompletion(const std::string& rawInput);

// Normalizes a remote directory path for cache keying (keeps "/" and "~", strips trailing '/').
std::string normalizeRemoteDirKey(const std::string& dir);

// Joins a base remote directory ("/", "~", "/a/b") with a child segment.
std::string joinRemotePath(const std::string& base, const std::string& child);

// Computes shell-style Tab completion over candidate subdirectory names.
struct RemoteCompletionOutcome {
  std::vector<std::string> matches;
  std::string completedPath; // non-empty if input text should be updated
  bool exactSingle = false;  // true if uniquely completed (completedPath ends with '/')
};
RemoteCompletionOutcome computeRemotePathCompletion(const RemotePathSplit& split,
                                                    const std::vector<std::string>& subdirs);

// Extracts folder display basename (e.g. "/a/b/scanbody" -> "scanbody", "/" -> "/").
std::string remoteBasename(const std::string& path);

// Extracts parent directory (e.g. "/a/b/scanbody" -> "/a/b", "/a" -> "/").
std::string remoteParentDir(const std::string& path);

// Formats compact byte sizes (e.g. "4.2M", "36K", "820B").
std::string formatByteSize(uint64_t bytes);

// Asynchronous OpenSSH client manager (zero external dependencies; uses system ssh).
// All network operations execute on background threads; poll results on the main UI thread.
class RemoteSshClient {
public:
  RemoteSshClient();
  ~RemoteSshClient();

  RemoteSshClient(const RemoteSshClient&) = delete;
  RemoteSshClient& operator=(const RemoteSshClient&) = delete;

  // Starts an async single-level directory listing (never recursive!).
  // `requestTag`: caller-defined integer (e.g. 0 = open folder into Layers, 1 = browse subdirs).
  uint64_t requestListFolder(const std::string& host, const std::string& remotePath,
                             int requestTag = 0);

  // Starts an async file download to local cache (instant cache hit if size+mtime match).
  uint64_t requestDownloadFile(const std::string& host, const std::string& remotePath,
                               uint64_t expectedSize, int64_t expectedMtime);

  // Cancels a specific active download by taskId (or all if taskId == 0).
  void cancelDownload(uint64_t taskId);

  // Returns current download progress [0..1] for an active taskId, or -1 if not active.
  float getDownloadProgress(uint64_t taskId) const;

  // Returns true if any directory listing or download is currently running.
  bool hasActiveListings() const;
  bool hasActiveDownloads() const;

  struct CompletedListing {
    uint64_t taskId = 0;
    int requestTag = 0;
    RemoteDirListing listing;
  };

  struct CompletedDownload {
    uint64_t taskId = 0;
    RemoteDownloadResult result;
  };

  // Drains completed async operations on the main thread.
  std::vector<CompletedListing> pollListings();
  std::vector<CompletedDownload> pollDownloads();

private:
  struct DownloadState {
    std::atomic<bool> cancel{false};
    std::atomic<uint64_t> bytesDone{0};
    uint64_t totalBytes = 0;
  };

  std::atomic<uint64_t> nextTaskId_{1};
  std::atomic<int> activeListings_{0};

  mutable std::mutex mutex_;
  std::unordered_map<uint64_t, std::shared_ptr<DownloadState>> activeDownloads_;
  std::vector<CompletedListing> completedListings_;
  std::vector<CompletedDownload> completedDownloads_;
  std::vector<std::thread> workers_;
  std::string controlDir_;

  void reapFinishedWorkersLocked();
};

} // namespace vitro
