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

#pragma once

#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace onvif {

// Manages FFmpeg subprocesses that capture JPEG snapshots from RTSP streams.
//
// Two modes per camera:
//   On-demand  — spawns ffmpeg -frames:v 1 on each grab() call.
//   Persistent — a background thread keeps ffmpeg running, continuously
//                overwriting a JPEG file.  grab() reads the file (sub-100 ms).
//
// Thread-safe: grab() may be called from any thread.
class RtspSnapshotManager {
 public:
  RtspSnapshotManager();
  ~RtspSnapshotManager();

  RtspSnapshotManager(const RtspSnapshotManager&)            = delete;
  RtspSnapshotManager& operator=(const RtspSnapshotManager&) = delete;

  // Set the path to the ffmpeg binary.  Must be called before start().
  // If not called, spawn_ffmpeg will fail.
  void set_ffmpeg_path(const std::string& path);

  // Register a camera for RTSP snapshots.
  // @p ip         camera IP (key used by grab())
  // @p rtsp_url   full RTSP URL, e.g. rtsp://192.168.10.66:554/stream1
  // @p user       RTSP username
  // @p password   RTSP password
  // @p persistent true = keep the stream alive; false = on-demand per grab()
  void add_camera(const std::string& ip,
                  const std::string& rtsp_url,
                  const std::string& user,
                  const std::string& password,
                  bool persistent);

  // Start persistent streams (call after all add_camera calls).
  void start();

  // Stop all persistent streams and wait for threads to exit.
  void stop();

  // Returns true if the camera IP is registered for RTSP snapshots.
  bool has_camera(const std::string& ip) const;

  // Grab a JPEG snapshot from the camera.  Returns empty vector on failure.
  // For persistent cameras, reads the latest JPEG from disk.
  // For on-demand cameras, spawns ffmpeg and waits for one frame.
  std::vector<unsigned char> grab(const std::string& ip);

  // Download a static FFmpeg build to @p install_dir if not already present.
  // Detects system architecture and downloads the matching archive from
  // johnvansickle.com.  Returns the full path to the ffmpeg binary on
  // success, or empty string on failure.
  static std::string EnsureFfmpeg(const std::string& install_dir);

 private:
  struct CameraEntry {
    std::string rtsp_url;
    std::string auth_url;  // rtsp://user:pass@host:port/path
    std::string snap_path; // /tmp/onvif_rtsp_<ip>.jpg
    bool        persistent{false};
    pid_t       pid{0};
    std::thread monitor;
    bool        monitor_started{false};
    bool        stopping{false};
  };

  mutable std::mutex mu_;
  std::map<std::string, CameraEntry> cameras_;
  std::string ffmpeg_path_;  // resolved by EnsureFfmpeg or fallback to "ffmpeg"
  bool started_{false};

  static std::string build_auth_url(const std::string& rtsp_url,
                                    const std::string& user,
                                    const std::string& password);
  static std::string snap_path_for(const std::string& ip);
  static std::vector<unsigned char> read_file(const std::string& path);
  static bool tcp_probe(const std::string& rtsp_url, int timeout_sec);

  void start_monitor(const std::string& ip, CameraEntry& cam);
  void run_persistent(const std::string& ip);
  pid_t spawn_ffmpeg(const std::string& auth_url,
                     const std::string& out_path,
                     bool persistent);
};

}  // namespace onvif
