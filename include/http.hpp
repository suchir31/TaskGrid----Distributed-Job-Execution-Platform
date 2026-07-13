#pragma once

#include <functional>
#include <map>
#include <string>

namespace taskgrid {

struct HttpRequest {
  std::string method;
  std::string path;
  std::string body;
};

struct HttpResponse {
  int status = 200;
  std::string body = "{}";
};

using Handler = std::function<HttpResponse(const HttpRequest &)>;

void serve_http(int port, const Handler &handler);
HttpResponse http_request(const std::string &host, int port,
                          const std::string &method, const std::string &path,
                          const std::string &body = "");

std::string json_escape(const std::string &value);
std::string json_string(const std::string &body, const std::string &key,
                        const std::string &fallback = "");
long json_integer(const std::string &body, const std::string &key,
                  long fallback = 0);

} // namespace taskgrid
