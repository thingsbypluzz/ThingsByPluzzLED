#ifndef SIM_BRIDGE_SHA1_H
#define SIM_BRIDGE_SHA1_H

#include <cstdint>
#include <string>

// Minimal self-contained SHA-1 (public domain, adapted from Steve Reid's
// 1997 implementation) - only needed to compute the WebSocket handshake's
// Sec-WebSocket-Accept header (RFC 6455 section 1.3). Not for anything
// security-sensitive.
namespace sim {
std::string sha1Digest(const std::string &input);  // 20 raw bytes
std::string base64Encode(const std::string &input);
}  // namespace sim

#endif
