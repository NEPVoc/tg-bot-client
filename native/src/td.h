// TDLib JSON client wrapper: loads modules/tdjson.dll at runtime (no import lib),
// runs td_receive on a worker thread and dispatches updates/callbacks on the UI thread.
#pragma once

#include <windows.h>

#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "json.h"

namespace tbc {

class TdClient {
 public:
  using Callback = std::function<void(const Json&)>;
  using UpdateHandler = std::function<void(const Json&)>;

  TdClient();
  ~TdClient();

  bool loadDll(const std::wstring& dllPath);
  bool isLoaded() const { return loaded_; }
  void setLogVerbosity(int level);

  void attach(HWND hwnd, UINT message);
  void setUpdateHandler(UpdateHandler handler) { updateHandler_ = std::move(handler); }

  void start();
  void stop();  // joins the worker thread and destroys the TDLib client
  bool isRunning() const { return running_; }

  void sendRequest(Json request, Callback cb);
  void sendRaw(const std::string& json);
  Json execute(const Json& request);

  // Called on the UI thread when the dispatch window receives the wake-up message.
  void pump();

 private:
  struct Fn;
  void workerLoop();

  struct OutEvent {
    Callback cb;
    Json payload;
  };

  Fn* fn_ = nullptr;
  void* client_ = nullptr;
  void* dll_ = nullptr;
  bool loaded_ = false;
  volatile bool running_ = false;
  volatile bool stopRequested_ = false;
  std::thread worker_;

  HWND hwnd_ = nullptr;
  UINT msg_ = 0;
  UpdateHandler updateHandler_;

  std::mutex pendingMu_;
  std::map<std::string, Callback> pending_;
  std::mutex outMu_;
  std::deque<OutEvent> outbox_;
  int64_t nextExtra_ = 1;
};

}  // namespace tbc
