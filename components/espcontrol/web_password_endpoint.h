#pragma once
#ifdef USE_WEBSERVER
#include <array>
#include <cstring>
#include "esphome/components/json/json_util.h"
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "web_password.h"

namespace espcontrol {

// Served from firmware so it works with any version of the web editor. Access
// control happens in the web server: once a password is set, every request,
// including these, needs it.
inline constexpr char WEB_PASSWORD_PAGE[] = R"html(<!doctype html>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Web password</title>
<style>body{font:16px system-ui;max-width:24rem;margin:2rem auto;padding:0 1rem}input,button{font:inherit;width:100%;box-sizing:border-box;padding:.6rem;margin:.3rem 0}</style>
<h1>Web password</h1>
<p id="state">Loading...</p>
<form id="form">
<input id="a" type="password" autocomplete="new-password" placeholder="New password (8-64 characters)" minlength="8" maxlength="64" required>
<input id="b" type="password" autocomplete="new-password" placeholder="Repeat new password" required>
<button>Save password</button>
</form>
<button id="remove" hidden>Remove password</button>
<p><a href="/">Back to the panel</a></p>
<script>
const $=id=>document.getElementById(id);
async function call(body){
  let init={};
  if(body!==undefined){
    // The panel rejects writes that do not carry its current settings epoch.
    const session=await (await fetch("/api/v1/reset",{cache:"no-store"})).json();
    init={method:"POST",headers:{"Content-Type":"application/json","X-EspControl-Epoch":String(session.epoch)},body:JSON.stringify(body)};
  }
  const r=await fetch("/api/v1/web-password",init);
  if(!r.ok)throw new Error(await r.text());
  return r.json();
}
function show(s){
  $("state").textContent=s.managed_by_yaml?"The password is set in this panel's ESPHome YAML.":s.enabled?"A password is set. Sign in as admin.":"No password is set. Anyone on your network can change this panel.";
  $("form").hidden=s.managed_by_yaml;$("remove").hidden=s.managed_by_yaml||!s.enabled;
}
$("form").onsubmit=async e=>{e.preventDefault();
  if($("a").value!==$("b").value){$("state").textContent="The passwords do not match.";return}
  try{await call({password:$("a").value});location.reload()}catch(x){$("state").textContent=x.message}};
$("remove").onclick=async()=>{if(confirm("Remove the password?"))try{show(await call({password:""}))}catch(x){$("state").textContent=x.message}};
call().then(show).catch(x=>$("state").textContent=x.message);
</script>)html";

class WebPasswordHandler final : public esphome::web_server_idf::AsyncWebHandler {
 public:
  bool canHandle(esphome::web_server_idf::AsyncWebServerRequest *request) const override {
    char path[esphome::web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    if (url == "/password") return request->method() == HTTP_GET;
    return (request->method() == HTTP_GET || request->method() == HTTP_POST) && url == "/api/v1/web-password";
  }
  size_t maximumBodySize() const override { return body_.size(); }
  bool canReceiveBody(esphome::web_server_idf::AsyncWebServerRequest *) override {
    received_ = 0;
    return true;
  }
  void handleBody(esphome::web_server_idf::AsyncWebServerRequest *, uint8_t *data, size_t len, size_t index,
                  size_t) override {
    if (index == 0) received_ = 0;
    if (data == nullptr || index != received_ || len > body_.size() - received_) {
      received_ = 0;
      return;
    }
    std::memcpy(body_.data() + received_, data, len);
    received_ += len;
  }
  void handleRequest(esphome::web_server_idf::AsyncWebServerRequest *request) override {
    httpd_req_t *raw = *request;
    char path[esphome::web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
    httpd_resp_set_hdr(raw, "Cache-Control", "no-store");
    if (request->url_to(path) == "/password") {
      httpd_resp_set_type(raw, "text/html; charset=utf-8");
      httpd_resp_set_hdr(raw, "X-Frame-Options", "DENY");
      httpd_resp_send(raw, WEB_PASSWORD_PAGE, HTTPD_RESP_USE_STRLEN);
      return;
    }
    if (request->method() == HTTP_POST) {
      const auto content_type = request->get_header("Content-Type");
      std::string password;
      const bool parsed = content_type.has_value() && *content_type == "application/json" && received_ > 0 &&
          esphome::json::parse_json(body_.data(), received_, [&](JsonObject root) {
            if (!root["password"].is<const char *>()) return false;
            password = root["password"].as<std::string>();
            return password.empty() || WebPassword::valid(password);
          });
      received_ = 0;
      if (!parsed || web_auth_managed_by_yaml()) {
        httpd_resp_send_err(raw, HTTPD_400_BAD_REQUEST, "Use 8 to 64 plain keyboard characters");
        return;
      }
      if (!web_password().save(password)) {
        httpd_resp_send_err(raw, HTTPD_500_INTERNAL_SERVER_ERROR, "The password could not be saved");
        return;
      }
    }
    const std::string response = esphome::json::build_json([](JsonObject root) {
      root["managed_by_yaml"] = web_auth_managed_by_yaml();
      root["enabled"] = web_auth_managed_by_yaml() || web_password().is_set();
    });
    httpd_resp_set_type(raw, "application/json");
    httpd_resp_send(raw, response.data(), response.size());
  }

 private:
  std::array<uint8_t, 256> body_{};
  size_t received_{0};
};

inline void register_web_password_endpoint(esphome::web_server_idf::AsyncWebServer &server) {
  static bool registered = false;
  if (!registered) {
    server.addHandler(new WebPasswordHandler());
    registered = true;
  }
}

}  // namespace espcontrol
#endif
