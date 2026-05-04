#include "ffmpeg_snapshot.hpp"

#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "absl/log/log.h"
#include "absl/status/status.h"

namespace onvif {
namespace {

constexpr const char* kFfmpegPath = "/root/ffmpeg/ffmpeg";
constexpr int kStartupProbeMillis = 3000;

bool file_exists(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool nonempty_file_exists(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

bool dir_exists(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

absl::Status ensure_dir(const std::string& path) {
  if (dir_exists(path)) return absl::OkStatus();
  if (mkdir(path.c_str(), 0755) == 0) return absl::OkStatus();
  if (errno == EEXIST && dir_exists(path)) return absl::OkStatus();
  return absl::InternalError("mkdir " + path + ": " + std::strerror(errno));
}

std::string shell_quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out += c;
    }
  }
  out += "'";
  return out;
}

absl::Status run_shell(const std::string& cmd) {
  const int rc = std::system(cmd.c_str());
  if (rc == -1)
    return absl::InternalError("system() failed for: " + cmd);
  if (!WIFEXITED(rc) || WEXITSTATUS(rc) != 0)
    return absl::InternalError("command failed: " + cmd);
  return absl::OkStatus();
}

std::string machine_arch() {
  struct utsname u {};
  if (uname(&u) != 0) return {};
  return u.machine;
}

std::string ffmpeg_url_for_arch(const std::string& arch) {
  static const std::map<std::string, std::string> kUrls = {
      {"x86_64", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-amd64-static.tar.xz"},
      {"amd64", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-amd64-static.tar.xz"},
      {"i386", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-i686-static.tar.xz"},
      {"i686", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-i686-static.tar.xz"},
      {"aarch64", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-arm64-static.tar.xz"},
      {"arm64", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-arm64-static.tar.xz"},
      {"armv7l", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-armhf-static.tar.xz"},
      {"armv6l", "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-armel-static.tar.xz"},
  };
  auto it = kUrls.find(arch);
  return it == kUrls.end() ? std::string() : it->second;
}

std::string safe_name(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
    out += ok ? c : '_';
  }
  return out.empty() ? "camera" : out;
}

std::string redact_rtsp_url(const std::string& url) {
  const size_t scheme = url.find("://");
  if (scheme == std::string::npos) return url;
  const size_t auth_start = scheme + 3;
  const size_t at = url.find('@', auth_start);
  if (at == std::string::npos) return url;
  return url.substr(0, auth_start) + "REDACTED@" + url.substr(at + 1);
}

std::string exit_summary(int status) {
  if (WIFEXITED(status)) {
    return "exit code " + std::to_string(WEXITSTATUS(status));
  }
  if (WIFSIGNALED(status)) {
    return "signal " + std::to_string(WTERMSIG(status));
  }
  return "unknown status";
}

std::string tail_file(const std::string& path, std::size_t max_bytes) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f.is_open()) return {};
  const std::streamoff size = f.tellg();
  if (size <= 0) return {};
  const std::streamoff start =
      size > static_cast<std::streamoff>(max_bytes)
          ? size - static_cast<std::streamoff>(max_bytes)
          : 0;
  f.seekg(start);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string default_rtsp_url(const CameraConfig& camera) {
  std::string host = camera.ip;
  const size_t colon = host.find(':');
  if (colon != std::string::npos) host = host.substr(0, colon);
  std::string url = "rtsp://";
  if (!camera.user.empty()) {
    url += camera.user;
    if (!camera.password.empty())
      url += ":" + camera.password;
    url += "@";
  }
  url += host + ":554";
  return url;
}

}  // namespace

FfmpegSnapshotManager::FfmpegSnapshotManager(std::string snapshot_dir)
    : snapshot_dir_(std::move(snapshot_dir)) {}

FfmpegSnapshotManager::~FfmpegSnapshotManager() {
  stop_all();
}

absl::Status FfmpegSnapshotManager::EnsureInstalled(
    const std::string& ffmpeg_path,
    const std::string& install_dir) {
  if (file_exists(ffmpeg_path)) return absl::OkStatus();

  const std::string arch = machine_arch();
  const std::string url = ffmpeg_url_for_arch(arch);
  if (url.empty()) {
    return absl::InternalError("unsupported architecture for ffmpeg: " + arch);
  }

  if (auto s = ensure_dir(install_dir); !s.ok()) {
    return s;
  }

  const std::string archive = "/tmp/onvif-recorder-ffmpeg.tar.xz";
  LOG(INFO) << "[ffmpeg] downloading static ffmpeg for " << arch;
  std::string cmd = "curl -fL --connect-timeout 20 --retry 3 -o " +
                    shell_quote(archive) + " " + shell_quote(url);
  if (auto s = run_shell(cmd); !s.ok()) {
    return s;
  }

  LOG(INFO) << "[ffmpeg] extracting to " << install_dir;
  cmd = "tar -xJf " + shell_quote(archive) +
        " --strip-components=1 -C " + shell_quote(install_dir);
  if (auto s = run_shell(cmd); !s.ok()) {
    return s;
  }

  if (!file_exists(ffmpeg_path)) {
    return absl::InternalError(
        "ffmpeg binary missing after extract: " + ffmpeg_path);
  }
  chmod(ffmpeg_path.c_str(), 0755);
  return absl::OkStatus();
}

std::string FfmpegSnapshotManager::snapshot_path(const CameraConfig& camera) const {
  const std::string key = !camera.id.empty() ? camera.id : camera.ip;
  return snapshot_dir_ + "/" + safe_name(key) + ".jpg";
}

absl::Status FfmpegSnapshotManager::start(const CameraConfig& camera) {
  if (auto s = ensure_dir(snapshot_dir_); !s.ok()) {
    return s;
  }
  const std::string rtsp_url = ffmpeg_snapshot_rtsp_url(camera);
  if (rtsp_url.empty()) {
    return absl::InternalError("no RTSP URL for camera " + camera.ip);
  }
  const std::string out = snapshot_path(camera);
  const std::string key = !camera.id.empty() ? camera.id : camera.ip;
  const std::string log_path = snapshot_dir_ + "/" + safe_name(key) + ".ffmpeg.log";

  const pid_t pid = fork();
  if (pid < 0)
    return absl::InternalError("fork ffmpeg: " + std::string(std::strerror(errno)));

  if (pid == 0) {
    const int null_fd = open("/dev/null", O_RDWR);
    if (null_fd >= 0)
      dup2(null_fd, STDIN_FILENO);
    const int log_fd = open(log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (log_fd >= 0) {
      dup2(log_fd, STDOUT_FILENO);
      dup2(log_fd, STDERR_FILENO);
      if (log_fd > STDERR_FILENO) close(log_fd);
    } else if (null_fd >= 0) {
      dup2(null_fd, STDOUT_FILENO);
      dup2(null_fd, STDERR_FILENO);
    }
    if (null_fd > STDERR_FILENO) close(null_fd);

    std::vector<std::string> args = {
        kFfmpegPath,
        "-hide_banner",
        "-loglevel", "warning",
        "-nostdin",
        "-rtsp_transport", "tcp",
        "-fflags", "nobuffer",
        "-flags", "low_delay",
        "-analyzeduration", "0",
        "-probesize", "32768",
        "-i", rtsp_url,
        "-an",
        "-vf", "fps=1",
        "-f", "image2",
        "-vcodec", "mjpeg",
        "-q:v", "2",
        "-update", "1",
        "-y", out,
    };
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (auto& arg : args)
      argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    execv(kFfmpegPath, argv.data());
    _exit(127);
  }

  processes_.push_back({camera.ip, pid});
  LOG(INFO) << "[ffmpeg] " << camera.ip << " "
            << redact_rtsp_url(rtsp_url) << " -> " << out
            << " (log " << log_path << ")";

  for (int waited = 0; waited < kStartupProbeMillis; waited += 100) {
    int status = 0;
    const pid_t rc = waitpid(pid, &status, WNOHANG);
    if (rc == pid) {
      const std::string tail = tail_file(log_path, 2048);
      std::string msg = "ffmpeg exited during startup for " + camera.ip +
                        " (" + exit_summary(status) + "); log=" + log_path;
      if (!tail.empty()) msg += "; tail: " + tail;
      return absl::InternalError(msg);
    }
    if (nonempty_file_exists(out)) {
      LOG(INFO) << "[ffmpeg] first snapshot ready for " << camera.ip;
      return absl::OkStatus();
    }
    usleep(100000);
  }

  LOG(WARNING) << "[ffmpeg] " << camera.ip
               << " has not produced a snapshot after "
               << kStartupProbeMillis << " ms; continuing. Check "
               << log_path << " if thumbnails stay missing.";
  return absl::OkStatus();
}

void FfmpegSnapshotManager::stop_all() {
  for (const auto& proc : processes_) {
    if (proc.pid <= 0) continue;
    kill(proc.pid, SIGTERM);
  }
  for (const auto& proc : processes_) {
    if (proc.pid <= 0) continue;
    for (int i = 0; i < 20; ++i) {
      int status = 0;
      const pid_t rc = waitpid(proc.pid, &status, WNOHANG);
      if (rc == proc.pid) break;
      usleep(100000);
    }
    int status = 0;
    if (waitpid(proc.pid, &status, WNOHANG) == 0) {
      kill(proc.pid, SIGKILL);
      waitpid(proc.pid, &status, 0);
    }
  }
  processes_.clear();
}

std::string ffmpeg_snapshot_rtsp_url(const CameraConfig& camera) {
  if (!camera.rtsp_url.empty()) return camera.rtsp_url;
  return default_rtsp_url(camera);
}

}  // namespace onvif
