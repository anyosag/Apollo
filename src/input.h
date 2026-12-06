/**
 * @file src/input.h
 * @brief Declarations for gamepad, keyboard, and mouse input handling.
 */
#pragma once

// standard includes
#include <chrono>  // [fork]
#include <functional>
#include <optional>  // [fork]
#include <string>  // [fork]

// local includes
#include "platform/common.h"
#include "thread_safe.h"
#include "crypto.h"

namespace fork_tweaks::client_cursor {
  struct session_t;  // [fork] fork/client_cursor.h
}

namespace input {
  struct input_t;

  void print(void *input);
  void reset(std::shared_ptr<input_t> &input);
  void passthrough(std::shared_ptr<input_t> &input, std::vector<std::uint8_t> &&input_data, const crypto::PERM& permission);

  [[nodiscard]] std::unique_ptr<platf::deinit_t> init();

  bool probe_gamepads();

  std::shared_ptr<input_t> alloc(safe::mail_t mail);

  /**
   * @brief [fork] For stock Moonlight for iOS: the fingers of its Touchscreen mode, which arrive as
   * mouse positions and clicks, reach Windows as touch (fork/touch_emulation.h). Call before input arrives.
   * @param input The client's input context.
   * @param device_name The client's name, for the log.
   */
  void enable_touch_emulation(std::shared_ptr<input_t> &input, const std::string &device_name);

  /**
   * @brief [fork] LuzLunar's Mac trackpad mode for this client: macOS points, clicks and scrolls, so
   * its synthetic touchpad only makes gestures, and Windows doesn't accelerate the pointer again
   * while the stream runs (fork/pointer_speed.h). Call before the client's input arrives.
   * @param input The client's input context.
   * @param device_name The client's name, for the log.
   */
  void enable_mac_trackpad(std::shared_ptr<input_t> &input, const std::string &device_name);

  /**
   * @brief [fork] The client draws the PC's pointer itself (fork/client_cursor.h): the relative
   * moves injected for it are added up there, each with its move. Call before input arrives.
   * @param input The client's input context.
   * @param cursor The stream's side of it.
   */
  void enable_client_cursor(std::shared_ptr<input_t> &input, std::shared_ptr<fork_tweaks::client_cursor::session_t> cursor);

  /**
   * @brief [fork] How long the client's gamepad states took to reach the virtual pad since the last
   * line (fork/gamepad_latency.h): a line once 10 s have passed and gamepad states arrived in them.
   * @param input The client's input context.
   * @param now The time now.
   * @return The line, or nothing.
   */
  std::optional<std::string> fork_gamepad_summary(std::shared_ptr<input_t> &input, std::chrono::steady_clock::time_point now);

  struct touch_port_t: public platf::touch_port_t {
    int env_width, env_height;

    // Offset x and y coordinates of the client
    float client_offsetX, client_offsetY;

    float scalar_inv;

    explicit operator bool() const {
      return width != 0 && height != 0 && env_width != 0 && env_height != 0;
    }
  };

  /**
   * @brief Scale the ellipse axes according to the provided size.
   * @param val The major and minor axis pair.
   * @param rotation The rotation value from the touch/pen event.
   * @param scalar The scalar cartesian coordinate pair.
   * @return The major and minor axis pair.
   */
  std::pair<float, float> scale_client_contact_area(const std::pair<float, float> &val, uint16_t rotation, const std::pair<float, float> &scalar);
}  // namespace input
