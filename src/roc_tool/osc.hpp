// osc.hpp — Open Sound Control 1.0 messages over UDP.
//
// What goes on the wire:
//
//   decode   messages and bundles (bundles are unpacked, their time tags
//            ignored).  Arguments  i h T F c r m  become whole numbers,
//            f d  become numbers,  s S  become texts.  b t N I [ ]  are
//            skipped.  Anything else makes the whole packet invalid.
//   encode   plain messages.  Whole numbers go out as  i  (or  h  when they
//            do not fit 32 bits), numbers as  f  (or  d  on request), texts
//            as  s .
//
// Every length comes from the network, so decode() checks each read against
// the size of the datagram and refuses what does not fit.
//
// UdpSocket is the same on Windows (WinSock2) and POSIX.

#ifndef ROC_TOOL__OSC_HPP_
#define ROC_TOOL__OSC_HPP_

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <mstcpip.h>
#  ifndef SIO_UDP_CONNRESET
#    define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#  endif
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

namespace roc
{
namespace osc
{

// The largest UDP payload, and so the largest OSC packet.
constexpr size_t kMaxDatagram = 65507;
// Limits on what one packet may unpack to.
constexpr size_t kMaxArguments = 8192;
constexpr size_t kMaxMessagesPerPacket = 256;
constexpr int kMaxBundleDepth = 4;

struct Argument
{
  enum class Type { Int, Float, String };
  Type type = Type::Int;
  int64_t i = 0;
  double f = 0.0;
  std::string s;
  bool wide = false;     // Float only: encode as 64 bit ( d ) instead of 32 ( f )

  bool is_number() const {return type != Type::String;}
  double number() const {return type == Type::Int ? static_cast<double>(i) : f;}

  static Argument integer(int64_t value)
  {
    Argument a; a.type = Type::Int; a.i = value; return a;
  }
  static Argument real(double value, bool wide_ = false)
  {
    Argument a; a.type = Type::Float; a.f = value; a.wide = wide_; return a;
  }
  static Argument text(std::string value)
  {
    Argument a; a.type = Type::String; a.s = std::move(value); return a;
  }
};

struct Message
{
  std::string address;
  std::vector<Argument> args;

  Message() = default;
  explicit Message(std::string address_) : address(std::move(address_)) {}

  Message & add(int value) {args.push_back(Argument::integer(value)); return *this;}
  Message & add(int64_t value) {args.push_back(Argument::integer(value)); return *this;}
  Message & add(float value) {args.push_back(Argument::real(value)); return *this;}
  Message & add(double value) {args.push_back(Argument::real(value)); return *this;}
  Message & add(const std::string & value) {args.push_back(Argument::text(value)); return *this;}
  Message & add(const char * value) {args.push_back(Argument::text(value)); return *this;}

  // "/live/song/get/tempo 120"
  std::string to_text() const
  {
    std::ostringstream out;
    out << address;
    for (const auto & a : args) {
      out << ' ';
      switch (a.type) {
        case Argument::Type::Int: out << a.i; break;
        case Argument::Type::Float: out << a.f; break;
        case Argument::Type::String: out << '"' << a.s << '"'; break;
      }
    }
    return out.str();
  }
};

namespace detail
{

inline void put_padded(std::vector<uint8_t> & out, const std::string & text)
{
  // A text ends at its first zero byte on the wire, so nothing after an
  // embedded zero is sent.
  const size_t length = std::strlen(text.c_str());
  out.insert(out.end(), text.begin(), text.begin() + static_cast<std::ptrdiff_t>(length));
  out.push_back(0);
  while (out.size() % 4 != 0) {
    out.push_back(0);
  }
}

inline void put_u32(std::vector<uint8_t> & out, uint32_t value)
{
  out.push_back(static_cast<uint8_t>(value >> 24));
  out.push_back(static_cast<uint8_t>(value >> 16));
  out.push_back(static_cast<uint8_t>(value >> 8));
  out.push_back(static_cast<uint8_t>(value));
}

inline void put_u64(std::vector<uint8_t> & out, uint64_t value)
{
  put_u32(out, static_cast<uint32_t>(value >> 32));
  put_u32(out, static_cast<uint32_t>(value));
}

// Reads a zero-terminated, zero-padded text.  false if it runs off the end.
inline bool get_padded(const uint8_t * data, size_t size, size_t & pos, std::string & text)
{
  const size_t start = pos;
  while (pos < size && data[pos] != 0) {
    ++pos;
  }
  if (pos >= size) {
    return false;
  }
  text.assign(reinterpret_cast<const char *>(data + start), pos - start);
  pos = (pos + 4) & ~static_cast<size_t>(3);  // the terminator and the padding
  return pos <= size;
}

inline bool get_u32(const uint8_t * data, size_t size, size_t & pos, uint32_t & value)
{
  if (size < 4 || pos > size - 4) {
    return false;
  }
  value = (static_cast<uint32_t>(data[pos]) << 24) | (static_cast<uint32_t>(data[pos + 1]) << 16) |
    (static_cast<uint32_t>(data[pos + 2]) << 8) | static_cast<uint32_t>(data[pos + 3]);
  pos += 4;
  return true;
}

inline bool get_u64(const uint8_t * data, size_t size, size_t & pos, uint64_t & value)
{
  uint32_t high = 0;
  uint32_t low = 0;
  if (!get_u32(data, size, pos, high) || !get_u32(data, size, pos, low)) {
    return false;
  }
  value = (static_cast<uint64_t>(high) << 32) | low;
  return true;
}

}  // namespace detail

inline std::vector<uint8_t> encode(const Message & message)
{
  std::vector<uint8_t> out;
  detail::put_padded(out, message.address);
  std::string tags = ",";
  for (const auto & a : message.args) {
    switch (a.type) {
      case Argument::Type::Int:
        tags += (a.i >= (std::numeric_limits<int32_t>::min)() &&
          a.i <= (std::numeric_limits<int32_t>::max)()) ? 'i' : 'h';
        break;
      case Argument::Type::Float: tags += a.wide ? 'd' : 'f'; break;
      case Argument::Type::String: tags += 's'; break;
    }
  }
  detail::put_padded(out, tags);
  for (size_t n = 0; n < message.args.size(); ++n) {
    const Argument & a = message.args[n];
    switch (tags[n + 1]) {
      case 'i': detail::put_u32(out, static_cast<uint32_t>(static_cast<int32_t>(a.i))); break;
      case 'h': detail::put_u64(out, static_cast<uint64_t>(a.i)); break;
      case 'f': {
          const float value = static_cast<float>(a.f);
          uint32_t bits = 0;
          std::memcpy(&bits, &value, sizeof(bits));
          detail::put_u32(out, bits);
          break;
        }
      case 'd': {
          uint64_t bits = 0;
          std::memcpy(&bits, &a.f, sizeof(bits));
          detail::put_u64(out, bits);
          break;
        }
      default: detail::put_padded(out, a.s); break;
    }
  }
  return out;
}

// One message.  false if the bytes are not a well-formed OSC message.
inline bool decode_message(const uint8_t * data, size_t size, Message & message)
{
  message = Message();
  size_t pos = 0;
  std::string tags;
  if (!detail::get_padded(data, size, pos, message.address) ||
    message.address.empty() || message.address[0] != '/')
  {
    return false;
  }
  if (pos >= size) {
    return true;  // an address and nothing else: old senders leave the tags out
  }
  if (!detail::get_padded(data, size, pos, tags) || tags.empty() || tags[0] != ',') {
    return false;
  }
  if (tags.size() - 1 > kMaxArguments) {
    return false;
  }
  for (size_t t = 1; t < tags.size(); ++t) {
    uint32_t word = 0;
    uint64_t wide = 0;
    switch (tags[t]) {
      case 'i':
        if (!detail::get_u32(data, size, pos, word)) {return false;}
        message.args.push_back(Argument::integer(static_cast<int32_t>(word)));
        break;
      case 'h':
        if (!detail::get_u64(data, size, pos, wide)) {return false;}
        message.args.push_back(Argument::integer(static_cast<int64_t>(wide)));
        break;
      case 'f': {
          if (!detail::get_u32(data, size, pos, word)) {return false;}
          float value = 0.0f;
          std::memcpy(&value, &word, sizeof(value));
          message.args.push_back(Argument::real(value));
          break;
        }
      case 'd': {
          if (!detail::get_u64(data, size, pos, wide)) {return false;}
          double value = 0.0;
          std::memcpy(&value, &wide, sizeof(value));
          message.args.push_back(Argument::real(value, true));
          break;
        }
      case 's': case 'S': {
          std::string text;
          if (!detail::get_padded(data, size, pos, text)) {return false;}
          message.args.push_back(Argument::text(std::move(text)));
          break;
        }
      case 'T': message.args.push_back(Argument::integer(1)); break;
      case 'F': message.args.push_back(Argument::integer(0)); break;
      case 'c': case 'r': case 'm':     // character, colour, MIDI: four bytes
        if (!detail::get_u32(data, size, pos, word)) {return false;}
        message.args.push_back(Argument::integer(static_cast<int64_t>(word)));
        break;
      case 't':                         // time tag: skipped
        if (!detail::get_u64(data, size, pos, wide)) {return false;}
        break;
      case 'b': {                       // blob: skipped
          if (!detail::get_u32(data, size, pos, word)) {return false;}
          if (word > size - pos) {return false;}
          const size_t padded = (static_cast<size_t>(word) + 3) & ~static_cast<size_t>(3);
          if (padded > size - pos) {return false;}
          pos += padded;
          break;
        }
      case 'N': case 'I': case '[': case ']':
        break;                          // no data
      default:
        return false;
    }
  }
  return true;
}

// One datagram: a message, or a bundle of messages and bundles.  Appends to
// `messages`; false if any part is malformed or a limit is exceeded, in
// which case nothing of this datagram should be used.
inline bool decode_packet(
  const uint8_t * data, size_t size, std::vector<Message> & messages, int depth = 0)
{
  static const char kBundle[8] = {'#', 'b', 'u', 'n', 'd', 'l', 'e', '\0'};
  if (size >= 16 && std::memcmp(data, kBundle, 8) == 0) {
    if (depth >= kMaxBundleDepth) {
      return false;
    }
    size_t pos = 16;  // "#bundle" and the time tag
    while (pos < size) {
      uint32_t length = 0;
      if (!detail::get_u32(data, size, pos, length)) {return false;}
      if (length == 0 || length % 4 != 0 || length > size - pos) {return false;}
      if (!decode_packet(data + pos, length, messages, depth + 1)) {return false;}
      pos += length;
    }
    return true;
  }
  if (messages.size() >= kMaxMessagesPerPacket) {
    return false;
  }
  Message message;
  if (!decode_message(data, size, message)) {
    return false;
  }
  messages.push_back(std::move(message));
  return true;
}

// "127.0.0.1:9000" for messages and logs.
inline std::string to_text(const sockaddr_in & address)
{
  char text[INET_ADDRSTRLEN] = {0};
  ::inet_ntop(AF_INET, &address.sin_addr, text, sizeof(text));
  return std::string(text) + ":" + std::to_string(ntohs(address.sin_port));
}

inline bool make_address(const std::string & host, uint16_t port, sockaddr_in & address)
{
  std::memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  return ::inet_pton(AF_INET, host.c_str(), &address.sin_addr) == 1;
}

// One UDP socket: bound to a local port, sends to any address.
class UdpSocket
{
public:
  UdpSocket() = default;
  UdpSocket(const UdpSocket &) = delete;
  UdpSocket & operator=(const UdpSocket &) = delete;
  ~UdpSocket() {close();}

  // port 0 lets the system pick one.  Bound to the loopback interface, or
  // to every interface when any_interface is true.
  bool open(uint16_t port, bool any_interface = false)
  {
    close();
#ifdef _WIN32
    static const bool started = [] {
        WSADATA wsa;
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
      }();
    if (!started) {
      return false;
    }
    const SOCKET created = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (created == INVALID_SOCKET) {
      return false;
    }
    socket_ = static_cast<long long>(created);
    // Nobody else may bind this port while it is open here.
    const BOOL exclusive = TRUE;
    ::setsockopt(
      native(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
      reinterpret_cast<const char *>(&exclusive), sizeof(exclusive));
    // Windows reports "port unreachable" for an earlier send as an error of
    // the next receive.  A receiver that went away is not an error here.
    BOOL report_reset = FALSE;
    DWORD returned = 0;
    ::WSAIoctl(
      native(), SIO_UDP_CONNRESET, &report_reset, sizeof(report_reset),
      nullptr, 0, &returned, nullptr, nullptr);
#else
    const int created = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (created < 0) {
      return false;
    }
    socket_ = created;
#endif
    sockaddr_in local;
    std::memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_port = htons(port);
    local.sin_addr.s_addr = htonl(any_interface ? INADDR_ANY : INADDR_LOOPBACK);
    if (::bind(native(), reinterpret_cast<sockaddr *>(&local), sizeof(local)) != 0) {
      close();
      return false;
    }
    return true;
  }

  bool is_open() const {return socket_ >= 0;}

  // The port this socket is bound to; 0 if it is not open.
  uint16_t port() const
  {
    if (!is_open()) {
      return 0;
    }
    sockaddr_in local;
    std::memset(&local, 0, sizeof(local));
#ifdef _WIN32
    int size = sizeof(local);
#else
    socklen_t size = sizeof(local);
#endif
    if (::getsockname(native(), reinterpret_cast<sockaddr *>(&local), &size) != 0) {
      return 0;
    }
    return ntohs(local.sin_port);
  }

  void close()
  {
    if (socket_ >= 0) {
#ifdef _WIN32
      ::closesocket(native());
#else
      ::close(native());
#endif
      socket_ = -1;
    }
  }

  bool send(const sockaddr_in & remote, const std::vector<uint8_t> & bytes)
  {
    if (!is_open() || bytes.empty() || bytes.size() > kMaxDatagram) {
      return false;
    }
    const auto sent = ::sendto(
      native(), reinterpret_cast<const char *>(bytes.data()), static_cast<int>(bytes.size()), 0,
      reinterpret_cast<const sockaddr *>(&remote), sizeof(remote));
    return static_cast<long long>(sent) == static_cast<long long>(bytes.size());
  }

  bool send(const sockaddr_in & remote, const Message & message)
  {
    return send(remote, encode(message));
  }

  bool send(const std::string & host, uint16_t port, const Message & message)
  {
    sockaddr_in remote;
    return make_address(host, port, remote) && send(remote, message);
  }

  // Waits up to timeout_ms for one datagram and unpacks it.  Returns 1 with
  // the messages it held, 0 if none arrived in time, -1 if one arrived that
  // is not valid OSC; `messages` is empty in the last two cases.
  int receive(std::vector<Message> & messages, int timeout_ms, sockaddr_in * sender = nullptr)
  {
    messages.clear();
    if (!is_open() || !wait(timeout_ms)) {
      return 0;
    }
    buffer_.resize(kMaxDatagram + 1);
    std::vector<uint8_t> & buffer = buffer_;
    sockaddr_in from;
    std::memset(&from, 0, sizeof(from));
#ifdef _WIN32
    int from_size = sizeof(from);
#else
    socklen_t from_size = sizeof(from);
#endif
    const auto size = ::recvfrom(
      native(), reinterpret_cast<char *>(buffer.data()), static_cast<int>(buffer.size()), 0,
      reinterpret_cast<sockaddr *>(&from), &from_size);
    if (sender != nullptr) {
      *sender = from;
    }
    if (size <= 0) {
      return size == 0 ? -1 : 0;   // an empty datagram is not OSC; an error is not a datagram
    }
    if (!decode_packet(buffer.data(), static_cast<size_t>(size), messages)) {
      messages.clear();
      return -1;
    }
    return 1;
  }

  // true if a datagram is waiting, after at most timeout_ms.
  bool wait(int timeout_ms)
  {
    if (!is_open()) {
      return false;
    }
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(native(), &readable);
    timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    return ::select(static_cast<int>(socket_) + 1, &readable, nullptr, nullptr, &timeout) > 0;
  }

  // Waits until one of the sockets has a datagram, at most timeout_ms.
  // Returns the index of one that has, or -1.
  static int wait_any(const std::vector<UdpSocket *> & sockets, int timeout_ms)
  {
    fd_set readable;
    FD_ZERO(&readable);
    long long highest = -1;
    for (const UdpSocket * socket : sockets) {
      if (socket != nullptr && socket->is_open()) {
        FD_SET(socket->native(), &readable);
        highest = socket->socket_ > highest ? socket->socket_ : highest;
      }
    }
    if (highest < 0) {
      return -1;
    }
    timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    if (::select(static_cast<int>(highest) + 1, &readable, nullptr, nullptr, &timeout) <= 0) {
      return -1;
    }
    for (size_t n = 0; n < sockets.size(); ++n) {
      if (sockets[n] != nullptr && sockets[n]->is_open() &&
        FD_ISSET(sockets[n]->native(), &readable))
      {
        return static_cast<int>(n);
      }
    }
    return -1;
  }

private:
#ifdef _WIN32
  SOCKET native() const {return static_cast<SOCKET>(socket_);}
#else
  int native() const {return static_cast<int>(socket_);}
#endif
  long long socket_ = -1;
  std::vector<uint8_t> buffer_;   // receive buffer, reused
};

}  // namespace osc
}  // namespace roc

#endif  // ROC_TOOL__OSC_HPP_
