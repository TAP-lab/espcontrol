#include "web_password.h"

#include <cstring>
#include <nvs.h>

#include "esphome/core/defines.h"
#include "panel_identity.h"
#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif

namespace espcontrol {
namespace {
constexpr char WEB_NAMESPACE[] = "espcontrol_web";
constexpr char WEB_KEY[] = "password";
}  // namespace

WebPassword &web_password() {
  static WebPassword instance;
  return instance;
}

bool web_auth_managed_by_yaml() {
  return panel_identity != nullptr && panel_identity->username()[0] != '\0';
}

void WebPassword::load_locked() {
  if (loaded_) return;
  nvs_handle_t handle;
  const auto opened = nvs_open(WEB_NAMESPACE, NVS_READONLY, &handle);
  if (opened == ESP_ERR_NVS_NOT_FOUND) {
    loaded_ = true;
    return;
  }
  if (opened != ESP_OK) return;  // Retry on the next request.
  char stored[MAX_LENGTH + 1]{};
  size_t size = sizeof(stored);
  const auto result = nvs_get_str(handle, WEB_KEY, stored, &size);
  nvs_close(handle);
  if (result == ESP_OK && valid(stored)) value_ = stored;
  loaded_ = result == ESP_OK || result == ESP_ERR_NVS_NOT_FOUND;
}

std::string WebPassword::get() {
  Guard guard(mutex_);
  load_locked();
  return value_;
}

bool WebPassword::save(const std::string &value) {
  if (!value.empty() && !valid(value)) return false;
  Guard guard(mutex_);
  nvs_handle_t handle;
  if (nvs_open(WEB_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
  esp_err_t result;
  if (value.empty()) {
    result = nvs_erase_key(handle, WEB_KEY);
    if (result == ESP_ERR_NVS_NOT_FOUND) result = ESP_OK;
  } else {
    result = nvs_set_str(handle, WEB_KEY, value.c_str());
  }
  if (result == ESP_OK) result = nvs_commit(handle);
  nvs_close(handle);
  if (result != ESP_OK) return false;
  value_ = value;
  loaded_ = true;
  return true;
}

}  // namespace espcontrol

// Hooks used by the bundled web server component.
extern "C" bool espcontrol_runtime_web_credentials(char *username, size_t username_size,
                                                   char *password, size_t password_size) {
  if (espcontrol::web_auth_managed_by_yaml()) return false;
  const std::string value = espcontrol::web_password().get();
  if (value.empty()) return false;
  std::strncpy(username, espcontrol::WebPassword::USERNAME, username_size - 1);
  username[username_size - 1] = '\0';
  std::strncpy(password, value.c_str(), password_size - 1);
  password[password_size - 1] = '\0';
  return true;
}

// The Wi-Fi recovery portal must stay usable while it is active. Only its own
// pages are opened up; configuration and control endpoints stay protected.
extern "C" bool espcontrol_web_path_is_public(const char *path) {
#ifdef USE_CAPTIVE_PORTAL
  auto *portal = esphome::captive_portal::global_captive_portal;
  if (portal != nullptr && portal->is_active()) {
    for (const char *open : {"/", "/config.json", "/wifisave", "/generate_204", "/hotspot-detect.html",
                             "/connecttest.txt", "/ncsi.txt"}) {
      if (std::strcmp(path, open) == 0) return true;
    }
  }
#else
  (void) path;
#endif
  return false;
}
