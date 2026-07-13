#include "http.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>

using namespace taskgrid;

int main() {
  const std::string host = std::getenv("SCHEDULER_HOST") ? std::getenv("SCHEDULER_HOST") : "localhost";
  const int port = std::getenv("SCHEDULER_PORT") ? std::stoi(std::getenv("SCHEDULER_PORT")) : 8080;
  const std::string worker_id = std::getenv("WORKER_ID") ? std::getenv("WORKER_ID")
      : std::getenv("HOSTNAME") ? std::string("worker-") + std::getenv("HOSTNAME")
      : "worker-" + std::to_string(::getpid());
  const std::string identity = "{\"worker_id\":\"" + json_escape(worker_id) + "\"}";
  while (true) {
    try {
      auto registration = http_request(host, port, "POST", "/workers/register", identity);
      if (registration.status != 200) throw std::runtime_error(registration.body);
      std::cout << worker_id << " registered" << std::endl;
      while (true) {
        auto response = http_request(host, port, "POST", "/workers/task", identity);
        if (response.status != 200) throw std::runtime_error(response.body);
        const std::string task_id = json_string(response.body, "task_id");
        if (task_id.empty()) { std::this_thread::sleep_for(std::chrono::seconds(1)); continue; }
        const std::string type = json_string(response.body, "type");
        const std::string payload = json_string(response.body, "payload");
        std::string state = "COMPLETED", result, error;
        try {
          if (type == "sleep") {
            const long ms = payload.empty() ? 1000 : std::stol(payload);
            if (ms < 0 || ms > 60000) throw std::runtime_error("sleep payload must be 0..60000 milliseconds");
            std::this_thread::sleep_for(std::chrono::milliseconds(ms)); result = "slept " + std::to_string(ms) + " ms";
          } else if (type == "cpu") {
            const long iterations = payload.empty() ? 1000000 : std::stol(payload); unsigned long long sum = 0;
            for (long i=0;i<iterations;++i) sum += static_cast<unsigned long long>(i); result=std::to_string(sum);
          } else if (type == "reverse") { result = std::string(payload.rbegin(), payload.rend()); }
          else throw std::runtime_error("unknown task type");
        } catch (const std::exception &e) { state="FAILED"; error=e.what(); }
        const std::string report = "{\"worker_id\":\""+json_escape(worker_id)+"\",\"state\":\""+state+"\",\"result\":\""+json_escape(result)+"\",\"error\":\""+json_escape(error)+"\"}";
        http_request(host, port, "POST", "/tasks/"+task_id+"/report", report);
        std::cout << task_id << " " << state << std::endl;
      }
    } catch (const std::exception &e) {
      std::cerr << "scheduler unavailable: " << e.what() << "; retrying" << std::endl;
      std::this_thread::sleep_for(std::chrono::seconds(2));
    }
  }
}
