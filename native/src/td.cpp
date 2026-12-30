#include "td.h"

#include <cstdio>

#include "common.h"
#include "log.h"

namespace tbc {

// Function pointers exported by tdjson.dll (TDLib JSON interface).
struct TdClient::Fn {
  using CreateFn = void* (*)();
  using DestroyFn = void (*)(void*);
  using SendFn = void (*)(void*, const char*);
  using ReceiveFn = const char* (*)(void*, double);
  using ExecuteFn = const char* (*)(void*, const char*);
  using SetLogVerbosityFn = void (*)(int);
  using SetLogFileFn = void (*)(const char*);
  using SetFatalCbFn = void (*)(void (*)(const char*));

  CreateFn create = nullptr;
  DestroyFn destroy = nullptr;
  SendFn send = nullptr;
  ReceiveFn receive = nullptr;
  ExecuteFn execute = nullptr;
  SetLogVerbosityFn setLogVerbosity = nullptr;
  SetLogFileFn setLogFile = nullptr;
  SetFatalCbFn setFatalCb = nullptr;
};

TdClient::TdClient() = default;

TdClient::~TdClient() {
  stop();
  if (dll_) {
    FreeLibrary(static_cast<HMODULE>(dll_));
    dll_ = nullptr;
  }
  delete fn_;
  fn_ = nullptr;
}

bool TdClient::loadDll(const std::wstring& dllPath) {
  if (loaded_) return true;
  HMODULE h = LoadLibraryW(dllPath.c_str());
  if (!h) {
    logError("tdjson.dll load failed, path=" + toUtf8(dllPath) + " err=" + std::to_string(GetLastError()));
    return false;
  }
  Fn* fn = new Fn();
  fn->create = reinterpret_cast<Fn::CreateFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_json_client_create")));
  fn->destroy = reinterpret_cast<Fn::DestroyFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_json_client_destroy")));
  fn->send = reinterpret_cast<Fn::SendFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_json_client_send")));
  fn->receive = reinterpret_cast<Fn::ReceiveFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_json_client_receive")));
  fn->execute = reinterpret_cast<Fn::ExecuteFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_json_client_execute")));
  fn->setLogVerbosity = reinterpret_cast<Fn::SetLogVerbosityFn>(
      reinterpret_cast<void*>(GetProcAddress(h, "td_set_log_verbosity_level")));
  fn->setLogFile = reinterpret_cast<Fn::SetLogFileFn>(reinterpret_cast<void*>(GetProcAddress(h, "td_set_log_file_path")));
  fn->setFatalCb = reinterpret_cast<Fn::SetFatalCbFn>(
      reinterpret_cast<void*>(GetProcAddress(h, "td_set_log_fatal_error_callback")));
  if (!fn->create || !fn->destroy || !fn->send || !fn->receive || !fn->execute) {
    logError("tdjson.dll is missing required exported functions");
    delete fn;
    FreeLibrary(h);
    return false;
  }
  delete fn_;
  fn_ = fn;
  dll_ = h;
  loaded_ = true;
  return true;
}

void TdClient::setLogVerbosity(int level) {
  if (fn_ && fn_->setLogVerbosity) fn_->setLogVerbosity(level);
}

void TdClient::attach(HWND hwnd, UINT message) {
  hwnd_ = hwnd;
  msg_ = message;
}

void TdClient::start() {
  if (!loaded_ || running_) return;
  stopRequested_ = false;
  client_ = fn_->create();
  if (!client_) {
    logError("td_json_client_create returned null");
    return;
  }
  running_ = true;
  worker_ = std::thread([this]() { this->workerLoop(); });
}

void TdClient::stop() {
  if (!running_) {
    if (client_ && fn_) {
      fn_->destroy(client_);
      client_ = nullptr;
    }
    return;
  }
  stopRequested_ = true;
  if (worker_.joinable()) worker_.join();
  running_ = false;
  if (client_ && fn_) {
    fn_->destroy(client_);
    client_ = nullptr;
  }
}

void TdClient::workerLoop() {
  while (!stopRequested_) {
    const char* raw = fn_->receive(client_, 0.15);
    if (!raw) continue;
    std::string text(raw);
    bool parsed = false;
    Json j = Json::parse(text, &parsed);
    if (!parsed) continue;
    std::string extra = j.str("@extra");
    OutEvent ev;
    if (!extra.empty()) {
      std::lock_guard<std::mutex> lock(pendingMu_);
      auto it = pending_.find(extra);
      if (it != pending_.end()) {
        ev.cb = std::move(it->second);
        pending_.erase(it);
      } else {
        continue;  // response for an already-forgotten request
      }
    }
    ev.payload = std::move(j);
    {
      std::lock_guard<std::mutex> lock(outMu_);
      outbox_.push_back(std::move(ev));
    }
    if (hwnd_) PostMessageW(hwnd_, msg_, 0, 0);
  }
  // Drain anything still queued in TDLib so pending responses are not lost silently.
  while (true) {
    const char* raw = fn_->receive(client_, 0.0);
    if (!raw) break;
    bool parsed = false;
    Json j = Json::parse(std::string(raw), &parsed);
    if (!parsed) continue;
    std::string extra = j.str("@extra");
    OutEvent ev;
    if (!extra.empty()) {
      std::lock_guard<std::mutex> lock(pendingMu_);
      auto it = pending_.find(extra);
      if (it == pending_.end()) continue;
      ev.cb = std::move(it->second);
      pending_.erase(it);
    }
    ev.payload = std::move(j);
    std::lock_guard<std::mutex> lock(outMu_);
    outbox_.push_back(std::move(ev));
  }
  if (hwnd_) PostMessageW(hwnd_, msg_, 0, 0);
}

void TdClient::sendRequest(Json request, Callback cb) {
  if (!running_ || !client_) {
    if (cb) {
      Json err = Json::object();
      err.set("@type", "error");
      err.set("code", 500);
      err.set("message", "TDLib client is not running");
      std::lock_guard<std::mutex> lock(outMu_);
      outbox_.push_back(OutEvent{std::move(cb), std::move(err)});
      if (hwnd_) PostMessageW(hwnd_, msg_, 0, 0);
    }
    return;
  }
  std::string extra = std::to_string(nextExtra_++);
  request.set("@extra", extra);
  if (cb) {
    std::lock_guard<std::mutex> lock(pendingMu_);
    pending_[extra] = std::move(cb);
  }
  fn_->send(client_, request.dump().c_str());
}

void TdClient::sendRaw(const std::string& json) {
  if (!running_ || !client_) return;
  fn_->send(client_, json.c_str());
}

Json TdClient::execute(const Json& request) {
  if (!loaded_ || !fn_ || !fn_->execute) return Json();
  const char* res = fn_->execute(nullptr, request.dump().c_str());
  if (!res) return Json();
  return Json::parse(std::string(res));
}

void TdClient::pump() {
  std::deque<OutEvent> local;
  {
    std::lock_guard<std::mutex> lock(outMu_);
    local.swap(outbox_);
  }
  for (auto& ev : local) {
    if (ev.cb) {
      ev.cb(ev.payload);
    } else if (updateHandler_) {
      updateHandler_(ev.payload);
    }
  }
}

}  // namespace tbc
