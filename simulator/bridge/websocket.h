#ifndef SIM_BRIDGE_WEBSOCKET_H
#define SIM_BRIDGE_WEBSOCKET_H

#include <functional>
#include <string>

namespace sim {

// Minimal single-client, text-frame-only WebSocket server (RFC 6455).
// No TLS, no compression, no ping/pong keepalive - fine for a local,
// single-developer, same-machine dev tool. A new connection replaces
// whatever client was previously attached.
class WebSocketServer {
 public:
  // Starts listening on `port` (background thread). Call once.
  void start(int port);

  // Called from the main firmware-loop thread (via simHeartbeat) to hand
  // off any inbound text messages received since the last call. Not
  // called from the network thread, so `onMessage` is always invoked on
  // the same thread as mockSetPin()/ISR dispatch - see EpoxyMockInterrupt.
  void drainInbound(const std::function<void(const std::string &)> &onMessage);

  // Queues a text message for the connected client (or drops it if none is
  // connected). Safe to call from the main thread; the network thread picks
  // it up and writes the framed bytes.
  void sendText(const std::string &message);
};

}  // namespace sim

#endif
