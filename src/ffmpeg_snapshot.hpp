#ifndef SRC_FFMPEG_SNAPSHOT_HPP_
#define SRC_FFMPEG_SNAPSHOT_HPP_

#include <sys/types.h>

#include <string>
#include <vector>

#include "absl/status/status.h"
#include "onvif_listener.hpp"

namespace onvif {

class FfmpegSnapshotManager {
 public:
  explicit FfmpegSnapshotManager(std::string snapshot_dir);
  ~FfmpegSnapshotManager();

  FfmpegSnapshotManager(const FfmpegSnapshotManager&) = delete;
  FfmpegSnapshotManager& operator=(const FfmpegSnapshotManager&) = delete;

  static absl::Status EnsureInstalled(
      const std::string& ffmpeg_path = "/root/ffmpeg/ffmpeg",
      const std::string& install_dir = "/root/ffmpeg");

  absl::Status start(const CameraConfig& camera);
  void stop_all();

  std::string snapshot_path(const CameraConfig& camera) const;

 private:
  struct Process {
    std::string camera_ip;
    pid_t pid{-1};
  };

  std::string snapshot_dir_;
  std::vector<Process> processes_;
};

std::string ffmpeg_snapshot_rtsp_url(const CameraConfig& camera);

}  // namespace onvif

#endif  // SRC_FFMPEG_SNAPSHOT_HPP_
