#pragma once

#include <mutex>
#include <string>

namespace espcontrol {

// Optional password for the built-in web interface, chosen at runtime and kept
// in NVS. YAML web_server.auth takes precedence when configured.
class WebPassword {
  using Guard = std::lock_guard<std::mutex>;

 public:
  static constexpr const char *USERNAME = "admin";
  static constexpr size_t MIN_LENGTH = 8;
  static constexpr size_t MAX_LENGTH = 64;

  static bool valid(const std::string &value) {
    if (value.size() < MIN_LENGTH || value.size() > MAX_LENGTH) return false;
    for (const unsigned char c : value)
      if (c < 0x20 || c > 0x7E) return false;
    return true;
  }
  std::string get();
  bool is_set() { return !get().empty(); }
  // An empty value removes the password.
  bool save(const std::string &value);
  bool clear() { return save(""); }

 private:
  void load_locked();
  std::mutex mutex_;
  std::string value_;
  bool loaded_{false};
};

WebPassword &web_password();
bool web_auth_managed_by_yaml();

}  // namespace espcontrol
