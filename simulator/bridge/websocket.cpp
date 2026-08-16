#include "websocket.h"
#include "sha1.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace sim {
namespace {

const char kWsMagicGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

// Assumption documented in websocket.h: single-frame text messages only,
// payload always < 65536 bytes (our largest message is a two-strip pixel
// frame, ~3.6KB as JSON - far under that), so the 64-bit extended-length
// frame variant is intentionally unsupported.
bool readExact(int fd, uint8_t *buf, size_t len) {
  size_t got = 0;
  while (got < len) {
    ssize_t n = recv(fd, buf + got, len - got, 0);
    if (n <= 0) return false;
    got += (size_t)n;
  }
  return true;
}

std::string extractHeader(const std::string &request, const std::string &name) {
  size_t pos = request.find(name);
  if (pos == std::string::npos) return "";
  pos += name.size();
  size_t end = request.find("\r\n", pos);
  std::string v = request.substr(pos, end - pos);
  while (!v.empty() && (v.front() == ' ')) v.erase(v.begin());
  while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
  return v;
}

void sendFrame(int fd, const std::string &payload) {
  std::vector<uint8_t> out;
  out.push_back(0x81);  // FIN=1, opcode=1 (text)
  size_t len = payload.size();
  if (len <= 125) {
    out.push_back((uint8_t)len);
  } else {
    out.push_back(126);
    out.push_back((uint8_t)(len >> 8));
    out.push_back((uint8_t)(len & 0xFF));
  }
  out.insert(out.end(), payload.begin(), payload.end());
  send(fd, out.data(), out.size(), MSG_NOSIGNAL);
}

}  // namespace

namespace {

// Function-local statics (Meyers singletons), NOT namespace-scope globals:
// SSD1306Ascii's `oled` global (in the .ino) calls clear() -> sendText()
// from ITS OWN static-initialization-time constructor, which can run
// before this translation unit's globals would otherwise be constructed -
// C++ does not guarantee cross-TU static init order. A plain `std::mutex
// g_outboundMutex;` here was hitting exactly that: writes into a
// not-yet-constructed deque/mutex, segfaulting. Function-local statics are
// guaranteed initialized on first use regardless of who calls first.
std::mutex &inboundMutex() { static std::mutex m; return m; }
std::deque<std::string> &inboundQueue() { static std::deque<std::string> q; return q; }
std::mutex &outboundMutex() { static std::mutex m; return m; }
std::deque<std::string> &outboundQueue() { static std::deque<std::string> q; return q; }
std::atomic<int> &clientFd() { static std::atomic<int> fd{-1}; return fd; }

void handleClient(int fd) {
  // --- HTTP upgrade handshake ---
  std::string request;
  char c;
  while (request.find("\r\n\r\n") == std::string::npos) {
    ssize_t n = recv(fd, &c, 1, 0);
    if (n <= 0) { close(fd); return; }
    request += c;
    if (request.size() > 8192) { close(fd); return; }  // malformed, bail
  }
  std::string key = extractHeader(request, "Sec-WebSocket-Key:");
  if (key.empty()) { close(fd); return; }
  std::string accept = base64Encode(sha1Digest(key + kWsMagicGuid));

  std::string response =
      "HTTP/1.1 101 Switching Protocols\r\n"
      "Upgrade: websocket\r\n"
      "Connection: Upgrade\r\n"
      "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
  send(fd, response.data(), response.size(), MSG_NOSIGNAL);

  clientFd() = fd;
  fprintf(stderr, "[ws] client connected\n");

  // --- frame read/write loop ---
  while (true) {
    // Drain any queued outbound messages first.
    {
      std::lock_guard<std::mutex> lock(outboundMutex());
      while (!outboundQueue().empty()) {
        sendFrame(fd, outboundQueue().front());
        outboundQueue().pop_front();
      }
    }

    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    struct timeval tv = {0, 5000};  // 5ms poll
    int r = select(fd + 1, &fds, nullptr, nullptr, &tv);
    if (r < 0) break;
    if (r == 0 || !FD_ISSET(fd, &fds)) continue;

    uint8_t header[2];
    if (!readExact(fd, header, 2)) break;
    uint8_t opcode = header[0] & 0x0F;
    bool masked = header[1] & 0x80;
    uint64_t len = header[1] & 0x7F;
    if (len == 126) {
      uint8_t ext[2];
      if (!readExact(fd, ext, 2)) break;
      len = (ext[0] << 8) | ext[1];
    } else if (len == 127) {
      // Unsupported per the documented size assumption above - bail rather
      // than mis-parse.
      break;
    }
    uint8_t maskKey[4] = {0, 0, 0, 0};
    if (masked && !readExact(fd, maskKey, 4)) break;

    std::vector<uint8_t> payload(len);
    if (len > 0 && !readExact(fd, payload.data(), len)) break;
    if (masked) {
      for (uint64_t i = 0; i < len; i++) payload[i] ^= maskKey[i % 4];
    }

    if (opcode == 0x8) break;  // close frame
    if (opcode == 0x1 && len > 0) {  // text frame
      std::lock_guard<std::mutex> lock(inboundMutex());
      inboundQueue().emplace_back(reinterpret_cast<char *>(payload.data()), len);
    }
  }

  close(fd);
  if (clientFd() == fd) clientFd() = -1;
  fprintf(stderr, "[ws] client disconnected\n");
}

void acceptLoop(int listenFd) {
  while (true) {
    struct sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    int fd = accept(listenFd, (struct sockaddr *)&clientAddr, &addrLen);
    if (fd < 0) continue;
    int prev = clientFd().exchange(-1);
    if (prev >= 0) close(prev);  // only one client at a time
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    handleClient(fd);  // blocks until this client disconnects, then loop
  }
}

}  // namespace

void WebSocketServer::start(int port) {
  int listenFd = socket(AF_INET, SOCK_STREAM, 0);
  int opt = 1;
  setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons((uint16_t)port);

  if (bind(listenFd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    fprintf(stderr, "[ws] bind() failed on port %d: %s\n", port, strerror(errno));
    return;
  }
  listen(listenFd, 1);
  fprintf(stderr, "[ws] listening on ws://127.0.0.1:%d\n", port);

  std::thread(acceptLoop, listenFd).detach();
}

void WebSocketServer::drainInbound(const std::function<void(const std::string &)> &onMessage) {
  std::deque<std::string> local;
  {
    std::lock_guard<std::mutex> lock(inboundMutex());
    local.swap(inboundQueue());
  }
  for (const auto &msg : local) onMessage(msg);
}

void WebSocketServer::sendText(const std::string &message) {
  // Queued unconditionally, even with no client connected yet, so the
  // `hello`/first OLED-boot-text messages aren't lost to a race against the
  // browser opening its connection - handleClient()'s loop flushes whatever
  // is pending as soon as a client attaches.
  std::lock_guard<std::mutex> lock(outboundMutex());
  outboundQueue().push_back(message);
  // Bound the queue so a stalled/slow (or absent) client can't grow memory
  // unbounded - drop the oldest frame(s), keeping the simulator responsive.
  while (outboundQueue().size() > 60) outboundQueue().pop_front();
}

}  // namespace sim
