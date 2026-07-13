#include "http.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

using namespace taskgrid;

namespace {
struct Task {
  std::string id, job_id, type, payload, state = "QUEUED", worker_id, result, error;
};
struct Job { std::string id, type; std::vector<std::string> task_ids; };
struct Worker { std::string id; std::string state = "IDLE"; long long last_seen = 0; };

std::mutex mutex_;
std::map<std::string, Job> jobs;
std::map<std::string, Task> tasks;
std::map<std::string, Worker> workers;
std::atomic<unsigned long> next_job{1}, next_task{1};

long long now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch()).count();
}
HttpResponse error(int status, const std::string &message) {
  return {status, "{\"error\":\"" + json_escape(message) + "\"}"};
}
std::string task_json(const Task &t) {
  return "{\"task_id\":\"" + t.id + "\",\"job_id\":\"" + t.job_id +
         "\",\"type\":\"" + t.type + "\",\"payload\":\"" + json_escape(t.payload) +
         "\",\"state\":\"" + t.state + "\",\"worker_id\":\"" + t.worker_id +
         "\",\"result\":\"" + json_escape(t.result) + "\",\"error\":\"" +
         json_escape(t.error) + "\"}";
}
HttpResponse route(const HttpRequest &req) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (req.method == "GET" && req.path == "/health") return {200, "{\"status\":\"ok\"}"};
  if (req.method == "POST" && req.path == "/jobs") {
    const long count = json_integer(req.body, "tasks", 0);
    const std::string type = json_string(req.body, "type");
    const std::string payload = json_string(req.body, "payload");
    if (count < 1 || count > 100000) return error(400, "tasks must be between 1 and 100000");
    if (type != "sleep" && type != "cpu" && type != "reverse")
      return error(400, "type must be sleep, cpu, or reverse");
    Job job{"job-" + std::to_string(next_job++), type, {}};
    for (long i = 0; i < count; ++i) {
      Task task{"task-" + std::to_string(next_task++), job.id, type, payload};
      job.task_ids.push_back(task.id); tasks.emplace(task.id, std::move(task));
    }
    const std::string id = job.id; jobs.emplace(id, std::move(job));
    return {201, "{\"job_id\":\"" + id + "\",\"tasks\":" + std::to_string(count) + "}"};
  }
  if (req.method == "GET" && req.path.rfind("/jobs/", 0) == 0) {
    const std::string id = req.path.substr(6);
    auto found = jobs.find(id); if (found == jobs.end()) return error(404, "job not found");
    std::map<std::string, int> counts{{"QUEUED",0},{"RUNNING",0},{"COMPLETED",0},{"FAILED",0}};
    for (const auto &tid : found->second.task_ids) ++counts[tasks.at(tid).state];
    std::string state = counts["FAILED"] ? "FAILED" : counts["COMPLETED"] == static_cast<int>(found->second.task_ids.size()) ? "COMPLETED" : counts["RUNNING"] ? "RUNNING" : "QUEUED";
    std::ostringstream out;
    out << "{\"job_id\":\"" << id << "\",\"type\":\"" << found->second.type << "\",\"state\":\"" << state
        << "\",\"counts\":{\"queued\":" << counts["QUEUED"] << ",\"running\":" << counts["RUNNING"]
        << ",\"completed\":" << counts["COMPLETED"] << ",\"failed\":" << counts["FAILED"] << "}}";
    return {200, out.str()};
  }
  if (req.method == "GET" && req.path.rfind("/tasks/", 0) == 0) {
    auto found = tasks.find(req.path.substr(7));
    return found == tasks.end() ? error(404, "task not found") : HttpResponse{200, task_json(found->second)};
  }
  if (req.method == "POST" && req.path == "/workers/register") {
    const std::string id = json_string(req.body, "worker_id"); if (id.empty()) return error(400, "worker_id is required");
    auto &worker = workers[id]; worker.id = id; worker.state = "IDLE"; worker.last_seen = now_ms();
    return {200, "{\"worker_id\":\"" + id + "\",\"registered\":true}"};
  }
  if (req.method == "GET" && req.path == "/workers") {
    std::string body = "{\"workers\":["; bool first = true;
    for (const auto &[id, w] : workers) { if (!first) body += ','; first = false; body += "{\"worker_id\":\""+id+"\",\"state\":\""+w.state+"\",\"last_seen_ms\":"+std::to_string(w.last_seen)+"}"; }
    return {200, body + "]}"};
  }
  if (req.method == "POST" && req.path == "/workers/task") {
    const std::string wid = json_string(req.body, "worker_id"); auto worker = workers.find(wid);
    if (worker == workers.end()) return error(404, "worker not registered");
    worker->second.last_seen = now_ms(); worker->second.state = "IDLE";
    for (auto &[id, task] : tasks) if (task.state == "QUEUED") {
      task.state = "RUNNING"; task.worker_id = wid; worker->second.state = "BUSY";
      return {200, "{\"task\":" + task_json(task) + "}"};
    }
    return {200, "{\"task\":null}"};
  }
  if (req.method == "POST" && req.path.rfind("/tasks/",0)==0 && req.path.find("/report",7)!=std::string::npos) {
    const auto suffix = req.path.find("/report", 7); const std::string id = req.path.substr(7, suffix-7);
    auto task = tasks.find(id); if (task == tasks.end()) return error(404, "task not found");
    const std::string wid = json_string(req.body,"worker_id"), state = json_string(req.body,"state");
    if (task->second.worker_id != wid) return error(409, "task is assigned to another worker");
    if (state != "COMPLETED" && state != "FAILED") return error(400, "state must be COMPLETED or FAILED");
    task->second.state=state; task->second.result=json_string(req.body,"result"); task->second.error=json_string(req.body,"error");
    auto worker=workers.find(wid); if(worker!=workers.end()){worker->second.state="IDLE";worker->second.last_seen=now_ms();}
    return {200,"{\"accepted\":true}"};
  }
  return error(404, "route not found");
}
}

int main() {
  const char *value = std::getenv("TASKGRID_PORT");
  serve_http(value ? std::stoi(value) : 8080, route);
}
