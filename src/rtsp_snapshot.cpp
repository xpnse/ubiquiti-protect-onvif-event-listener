// Copyright 2026 Daniel W
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "rtsp_snapshot.hpp"

#include <arpa/inet.h>
#include <curl/curl.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>

#include "absl/log/log.h"

namespace onvif {

namespace {

constexpr int kOnDemandTimeoutSec = 10;
constexpr int kRestartDelaySec    = 30;
constexpr int kProbeTimeoutSec    = 3;

// NOLINTNEXTLINE(whitespace/line_length)
constexpr const char kFfmpegUrlBase[] = "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-";

size_t file_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* f = static_cast<std::FILE*>(userdata);
  return std::fwrite(ptr, size, nmemb, f);
}

bool download_file(const std::string& url, const std::string& path) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;

  CURL* curl = curl_easy_init();
  if (!curl) {
    std::fclose(f);
    return false;
  }
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, file_write_cb);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);  // NOLINT(runtime/int)
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);  // NOLINT(runtime/int)
  CURLcode rc = curl_easy_perform(curl);
  long http_code = 0;  // NOLINT(runtime/int)
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
  curl_easy_cleanup(curl);
  std::fclose(f);

  if (rc != CURLE_OK || http_code != 200) {
    std::remove(path.c_str());
    return false;
  }
  return true;
}

std::string detect_arch_suffix() {
  struct utsname u;
  if (uname(&u) != 0) return "";
  std::string machine(u.machine);
  if (machine == "x86_64" || machine == "amd64")   return "amd64";
  if (machine == "i686" || machine == "i386")       return "i686";
  if (machine == "aarch64" || machine == "arm64")   return "arm64";
  if (machine == "armv7l")                          return "armhf";
  if (machine == "armv6l" || machine == "armv5tel") return "armel";
  return "";
}

}  // namespace

RtspSnapshotManager::RtspSnapshotManager() = default;

RtspSnapshotManager::~RtspSnapshotManager() {
  stop();
}

std::string RtspSnapshotManager::EnsureFfmpeg(const std::string& install_dir) {
  (void)mkdir(install_dir.c_str(), 0755);
  const std::string ffmpeg_bin = install_dir + "/ffmpeg";

  // Already present?
  if (access(ffmpeg_bin.c_str(), X_OK) == 0) {
    LOG(INFO) << "[ffmpeg] found at " << ffmpeg_bin;
    return ffmpeg_bin;
  }

  const std::string arch = detect_arch_suffix();
  if (arch.empty()) {
    LOG(ERROR) << "[ffmpeg] unsupported architecture, cannot auto-download";
    return "";
  }

  const std::string url = std::string(kFfmpegUrlBase)
      + arch + "-static.tar.xz";
  const std::string archive = install_dir + "/ffmpeg-release.tar.xz";

  LOG(INFO) << "[ffmpeg] downloading static build for " << arch
            << " from " << url;

  if (!download_file(url, archive)) {
    LOG(ERROR) << "[ffmpeg] download failed";
    return "";
  }

  // Extract ffmpeg and ffprobe binaries from the archive.
  // The tarball contains a top-level directory like ffmpeg-7.1-amd64-static/.
  std::string cmd = "cd " + install_dir
      + " && tar xf ffmpeg-release.tar.xz --wildcards '*/ffmpeg' '*/ffprobe'"
        " --strip-components=1"
      + " && rm -f ffmpeg-release.tar.xz";
  int rc = std::system(cmd.c_str());  // NOLINT
  if (rc != 0) {
    LOG(ERROR) << "[ffmpeg] tar extraction failed (exit " << rc << ")";
    std::remove(archive.c_str());
    return "";
  }

  if (access(ffmpeg_bin.c_str(), X_OK) != 0) {
    LOG(ERROR) << "[ffmpeg] binary not found after extraction";
    return "";
  }

  LOG(INFO) << "[ffmpeg] installed to " << ffmpeg_bin;
  return ffmpeg_bin;
}

void RtspSnapshotManager::set_ffmpeg_path(const std::string& path) {
  ffmpeg_path_ = path;
}

std::string RtspSnapshotManager::build_auth_url(
    const std::string& rtsp_url,
    const std::string& user,
    const std::string& password) {
  if (user.empty() && password.empty()) return rtsp_url;
  const auto scheme_end = rtsp_url.find("://");
  if (scheme_end == std::string::npos) return rtsp_url;
  std::string scheme = rtsp_url.substr(0, scheme_end + 3);
  std::string rest   = rtsp_url.substr(scheme_end + 3);
  return scheme + user + ":" + password + "@" + rest;
}

std::string RtspSnapshotManager::snap_path_for(const std::string& ip) {
  std::string safe_ip = ip;
  std::replace(safe_ip.begin(), safe_ip.end(), ':', '_');
  return "/tmp/onvif_rtsp_" + safe_ip + ".jpg";
}

void RtspSnapshotManager::add_camera(const std::string& ip,
                                     const std::string& rtsp_url,
                                     const std::string& user,
                                     const std::string& password,
                                     bool persistent) {
  std::lock_guard<std::mutex> lk(mu_);
  CameraEntry entry;
  entry.rtsp_url   = rtsp_url;
  entry.auth_url   = build_auth_url(rtsp_url, user, password);
  entry.snap_path  = snap_path_for(ip);
  entry.persistent = persistent;
  cameras_[ip] = std::move(entry);
  LOG(INFO) << "[rtsp] registered " << ip
            << (persistent ? " (persistent)" : " (on-demand)")
            << " \u2192 " << rtsp_url;
}

bool RtspSnapshotManager::tcp_probe(const std::string& rtsp_url,
                                    int timeout_sec) {
  auto scheme_end = rtsp_url.find("://");
  if (scheme_end == std::string::npos) return false;
  std::string hostport = rtsp_url.substr(scheme_end + 3);
  auto at = hostport.find('@');
  if (at != std::string::npos) hostport = hostport.substr(at + 1);
  auto slash = hostport.find('/');
  if (slash != std::string::npos) hostport = hostport.substr(0, slash);

  std::string host;
  std::string port = "554";
  auto colon = hostport.rfind(':');
  if (colon != std::string::npos) {
    host = hostport.substr(0, colon);
    port = hostport.substr(colon + 1);
  } else {
    host = hostport;
  }

  struct addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0) return false;

  int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (fd < 0) {
    freeaddrinfo(res);
    return false;
  }

  int flags = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, flags | O_NONBLOCK);

  int rc = connect(fd, res->ai_addr, res->ai_addrlen);
  freeaddrinfo(res);

  if (rc == 0) {
    close(fd);
    return true;
  }
  if (errno != EINPROGRESS) {
    close(fd);
    return false;
  }

  fd_set wfds;
  FD_ZERO(&wfds);
  FD_SET(fd, &wfds);
  struct timeval tv{timeout_sec, 0};
  rc = select(fd + 1, nullptr, &wfds, nullptr, &tv);
  if (rc <= 0) {
    close(fd);
    return false;
  }

  int err = 0;
  socklen_t len = sizeof(err);
  getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
  close(fd);
  return err == 0;
}

void RtspSnapshotManager::start_monitor(const std::string& ip,
                                        CameraEntry& cam) {
  if (cam.monitor_started) return;
  cam.monitor_started = true;
  cam.monitor = std::thread(&RtspSnapshotManager::run_persistent, this, ip);
}

void RtspSnapshotManager::start() {
  std::lock_guard<std::mutex> lk(mu_);
  if (started_) return;
  started_ = true;
  for (auto& [ip, cam] : cameras_) {
    if (!cam.persistent) continue;
    if (tcp_probe(cam.rtsp_url, kProbeTimeoutSec)) {
      start_monitor(ip, cam);
    } else {
      LOG(WARNING) << "[rtsp] " << ip
                   << " unreachable at startup, will start on first event";
    }
  }
}

void RtspSnapshotManager::stop() {
  std::lock_guard<std::mutex> lk(mu_);
  if (!started_) return;
  for (auto& [ip, cam] : cameras_) {
    cam.stopping = true;
    if (cam.pid > 0) {
      kill(cam.pid, SIGTERM);
    }
  }
  mu_.unlock();
  for (auto& [ip, cam] : cameras_) {
    if (cam.monitor.joinable()) cam.monitor.join();
  }
  mu_.lock();
  for (auto& [ip, cam] : cameras_) {
    if (cam.pid > 0) {
      int status = 0;
      waitpid(cam.pid, &status, WNOHANG);
      cam.pid = 0;
    }
  }
  started_ = false;
}

bool RtspSnapshotManager::has_camera(const std::string& ip) const {
  std::lock_guard<std::mutex> lk(mu_);
  return cameras_.count(ip) > 0;
}

std::vector<unsigned char> RtspSnapshotManager::grab(const std::string& ip) {
  std::string auth_url;
  std::string snap_path;
  bool persistent = false;
  {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = cameras_.find(ip);
    if (it == cameras_.end()) return {};
    auth_url   = it->second.auth_url;
    snap_path  = it->second.snap_path;
    persistent = it->second.persistent;
  }

  if (persistent) {
    {
      std::lock_guard<std::mutex> lk(mu_);
      auto it = cameras_.find(ip);
      if (it != cameras_.end() && !it->second.monitor_started) {
        LOG(INFO) << "[rtsp] " << ip
                  << " starting persistent stream on first event";
        start_monitor(ip, it->second);
      }
    }
    auto data = read_file(snap_path);
    if (data.empty()) {
      LOG(WARNING) << "[rtsp] " << ip
                   << " persistent snapshot file not yet available";
    }
    return data;
  }

  // On-demand: spawn ffmpeg for a single frame.
  pid_t pid = spawn_ffmpeg(auth_url, snap_path, false);
  if (pid <= 0) {
    LOG(WARNING) << "[rtsp] " << ip << " failed to spawn ffmpeg";
    return {};
  }

  int status = 0;
  int elapsed = 0;
  while (elapsed < kOnDemandTimeoutSec) {
    pid_t w = waitpid(pid, &status, WNOHANG);
    if (w > 0) break;
    if (w < 0) {
      LOG(WARNING) << "[rtsp] " << ip << " waitpid error: "
                   << std::strerror(errno);
      return {};
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    elapsed++;
  }
  if (elapsed >= kOnDemandTimeoutSec) {
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    LOG(WARNING) << "[rtsp] " << ip << " ffmpeg timed out after "
                 << kOnDemandTimeoutSec << "s";
    return {};
  }

  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    LOG(WARNING) << "[rtsp] " << ip << " ffmpeg exited with status "
                 << (WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    return {};
  }

  return read_file(snap_path);
}

pid_t RtspSnapshotManager::spawn_ffmpeg(const std::string& auth_url,
                                        const std::string& out_path,
                                        bool persistent) {
  pid_t pid = fork();
  if (pid < 0) {
    LOG(ERROR) << "[rtsp] fork() failed: " << std::strerror(errno);
    return -1;
  }
  if (pid == 0) {
    std::freopen("/dev/null", "w", stdout);  // NOLINT
    std::freopen("/dev/null", "w", stderr);  // NOLINT

    if (persistent) {
      execl(ffmpeg_path_.c_str(), "ffmpeg",
            "-fflags", "nobuffer+genpts+discardcorrupt",
            "-flags", "low_delay",
            "-avioflags", "direct",
            "-analyzeduration", "0",
            "-probesize", "32768",
            "-rtsp_transport", "tcp",
            "-i", auth_url.c_str(),
            "-r", "1",
            "-update", "1",
            "-q:v", "2",
            "-y", out_path.c_str(),
            nullptr);
    } else {
      execl(ffmpeg_path_.c_str(), "ffmpeg",
            "-fflags", "nobuffer",
            "-analyzeduration", "0",
            "-probesize", "32768",
            "-rtsp_transport", "tcp",
            "-i", auth_url.c_str(),
            "-frames:v", "1",
            "-q:v", "2",
            "-y", out_path.c_str(),
            nullptr);
    }
    _exit(127);
  }
  return pid;
}

void RtspSnapshotManager::run_persistent(const std::string& ip) {
  LOG(INFO) << "[rtsp] starting persistent stream for " << ip;

  while (true) {
    std::string auth_url;
    std::string snap_path;
    std::string rtsp_url;
    {
      std::lock_guard<std::mutex> lk(mu_);
      auto it = cameras_.find(ip);
      if (it == cameras_.end() || it->second.stopping) return;
      auth_url  = it->second.auth_url;
      snap_path = it->second.snap_path;
      rtsp_url  = it->second.rtsp_url;
    }

    if (!tcp_probe(rtsp_url, kProbeTimeoutSec)) {
      LOG(INFO) << "[rtsp] " << ip << " unreachable, retrying in "
                << kRestartDelaySec << "s";
      std::this_thread::sleep_for(std::chrono::seconds(kRestartDelaySec));
      continue;
    }

    pid_t pid = spawn_ffmpeg(auth_url, snap_path, true);
    if (pid <= 0) {
      LOG(ERROR) << "[rtsp] " << ip << " failed to spawn ffmpeg, retrying in "
                 << kRestartDelaySec << "s";
      std::this_thread::sleep_for(std::chrono::seconds(kRestartDelaySec));
      continue;
    }

    {
      std::lock_guard<std::mutex> lk(mu_);
      auto it = cameras_.find(ip);
      if (it != cameras_.end()) it->second.pid = pid;
    }

    LOG(INFO) << "[rtsp] " << ip << " ffmpeg started (pid " << pid << ")";

    int status = 0;
    while (true) {
      pid_t w = waitpid(pid, &status, WNOHANG);
      if (w > 0) break;

      {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = cameras_.find(ip);
        if (it != cameras_.end() && it->second.stopping) {
          kill(pid, SIGTERM);
          waitpid(pid, &status, 0);
          LOG(INFO) << "[rtsp] " << ip << " stopped";
          return;
        }
      }

      std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    {
      std::lock_guard<std::mutex> lk(mu_);
      auto it = cameras_.find(ip);
      if (it != cameras_.end()) {
        it->second.pid = 0;
        if (it->second.stopping) return;
      }
    }

    LOG(WARNING) << "[rtsp] " << ip << " ffmpeg exited (status "
                 << (WIFEXITED(status) ? WEXITSTATUS(status) : -1)
                 << "), restarting in " << kRestartDelaySec << "s";
    std::this_thread::sleep_for(std::chrono::seconds(kRestartDelaySec));
  }
}

std::vector<unsigned char> RtspSnapshotManager::read_file(
    const std::string& path) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f.is_open()) return {};
  auto size = f.tellg();
  if (size <= 0) return {};
  f.seekg(0);
  std::vector<unsigned char> buf(static_cast<size_t>(size));
  f.read(reinterpret_cast<char*>(buf.data()), size);
  if (!f.good()) return {};
  return buf;
}

}  // namespace onvif
