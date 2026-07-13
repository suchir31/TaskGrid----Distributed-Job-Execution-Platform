#include "http.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace taskgrid {
namespace {

void send_all(int fd, const std::string &data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const auto n = ::send(fd, data.data() + sent, data.size() - sent, 0);
    if (n <= 0) throw std::runtime_error("socket send failed");
    sent += static_cast<std::size_t>(n);
  }
}

std::string receive_message(int fd) {
  std::string data;
  char buffer[4096];
  std::size_t expected = std::string::npos;
  while (true) {
    const auto n = ::recv(fd, buffer, sizeof(buffer), 0);
    if (n <= 0) break;
    data.append(buffer, static_cast<std::size_t>(n));
    const auto header_end = data.find("\r\n\r\n");
    if (header_end != std::string::npos && expected == std::string::npos) {
      std::smatch match;
      const std::string headers = data.substr(0, header_end);
      if (std::regex_search(headers, match,
                            std::regex("Content-Length:\\s*(\\d+)",
                                       std::regex::icase))) {
        expected = header_end + 4 + std::stoul(match[1].str());
      } else {
        expected = header_end + 4;
      }
    }
    if (expected != std::string::npos && data.size() >= expected) break;
  }
  return data;
}

std::string reason(int status) {
  if (status == 200) return "OK";
  if (status == 201) return "Created";
  if (status == 204) return "No Content";
  if (status == 400) return "Bad Request";
  if (status == 404) return "Not Found";
  if (status == 409) return "Conflict";
  return "Internal Server Error";
}

void handle_connection(int fd, Handler handler) {
  try {
    const std::string raw = receive_message(fd);
    const auto line_end = raw.find("\r\n");
    const auto header_end = raw.find("\r\n\r\n");
    if (line_end == std::string::npos || header_end == std::string::npos) {
      throw std::runtime_error("invalid HTTP request");
    }
    HttpRequest request;
    std::istringstream first(raw.substr(0, line_end));
    first >> request.method >> request.path;
    request.body = raw.substr(header_end + 4);
    const HttpResponse response = handler(request);
    std::ostringstream out;
    out << "HTTP/1.1 " << response.status << ' ' << reason(response.status)
        << "\r\nContent-Type: application/json\r\nContent-Length: "
        << response.body.size() << "\r\nConnection: close\r\n\r\n"
        << response.body;
    send_all(fd, out.str());
  } catch (const std::exception &e) {
    const std::string body = "{\"error\":\"" + json_escape(e.what()) + "\"}";
    try {
      send_all(fd, "HTTP/1.1 400 Bad Request\r\nContent-Type: application/json\r\nContent-Length: " +
                       std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    } catch (...) {}
  }
  ::close(fd);
}

} // namespace

void serve_http(int port, const Handler &handler) {
  const int server = ::socket(AF_INET, SOCK_STREAM, 0);
  if (server < 0) throw std::runtime_error("could not create server socket");
  int reuse = 1;
  ::setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = INADDR_ANY;
  address.sin_port = htons(static_cast<uint16_t>(port));
  if (::bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0 ||
      ::listen(server, 64) < 0) {
    throw std::runtime_error(std::string("could not listen: ") + std::strerror(errno));
  }
  std::cout << "Listening on 0.0.0.0:" << port << std::endl;
  while (true) {
    const int client = ::accept(server, nullptr, nullptr);
    if (client >= 0) std::thread(handle_connection, client, handler).detach();
  }
}

HttpResponse http_request(const std::string &host, int port,
                          const std::string &method, const std::string &path,
                          const std::string &body) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo *addresses = nullptr;
  if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &addresses) != 0)
    throw std::runtime_error("could not resolve scheduler host");
  int fd = -1;
  for (auto *address = addresses; address; address = address->ai_next) {
    fd = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
    if (fd >= 0 && ::connect(fd, address->ai_addr, address->ai_addrlen) == 0) break;
    if (fd >= 0) ::close(fd);
    fd = -1;
  }
  ::freeaddrinfo(addresses);
  if (fd < 0) throw std::runtime_error("could not connect to scheduler");
  std::ostringstream request;
  request << method << ' ' << path << " HTTP/1.1\r\nHost: " << host
          << "\r\nContent-Type: application/json\r\nContent-Length: " << body.size()
          << "\r\nConnection: close\r\n\r\n" << body;
  send_all(fd, request.str());
  const std::string raw = receive_message(fd);
  ::close(fd);
  const auto first_space = raw.find(' ');
  const auto body_pos = raw.find("\r\n\r\n");
  if (first_space == std::string::npos || body_pos == std::string::npos)
    throw std::runtime_error("invalid scheduler response");
  return {std::stoi(raw.substr(first_space + 1, 3)), raw.substr(body_pos + 4)};
}

std::string json_escape(const std::string &value) {
  std::string out;
  for (char c : value) {
    if (c == '"' || c == '\\') out.push_back('\\');
    if (c == '\n') out += "\\n";
    else if (c != '\r') out.push_back(c);
  }
  return out;
}

std::string json_string(const std::string &body, const std::string &key,
                        const std::string &fallback) {
  std::smatch match;
  const std::regex pattern("\\\"" + key + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
  return std::regex_search(body, match, pattern) ? match[1].str() : fallback;
}

long json_integer(const std::string &body, const std::string &key, long fallback) {
  std::smatch match;
  const std::regex pattern("\\\"" + key + "\\\"\\s*:\\s*(-?\\d+)");
  return std::regex_search(body, match, pattern) ? std::stol(match[1].str()) : fallback;
}

} // namespace taskgrid
