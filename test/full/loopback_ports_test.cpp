// loopback_ports_test.cpp — with the loopback interface as the only one, the
// DDS ports of a node listen on 127.0.0.1 and on nothing else (patch 2 in
// cmake/roc_patches.cmake).
//
// The probe: a packet to a UDP port nobody listens on is answered with "port
// unreachable", which a connected socket reports as an error.  127.0.0.2 is
// this computer as well, so a port that listens on every address takes a
// packet there, and one that listens on 127.0.0.1 alone does not.
//
// Run it with CYCLONEDDS_URI set to the loopback interface and with a
// ROS_DOMAIN_ID that nothing else uses.

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <memory>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_type = SOCKET;
static void close_socket(socket_type s) {closesocket(s);}
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using socket_type = int;
static void close_socket(socket_type s) {close(s);}
#endif

#include "rclcpp/rclcpp.hpp"

// 1: somebody listens there, 0: nobody does, -1: could not find out.
static int listens(const char * address, int port)
{
  const socket_type s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(static_cast<unsigned short>(port));
  inet_pton(AF_INET, address, &to.sin_addr);
  if (connect(s, reinterpret_cast<sockaddr *>(&to), sizeof(to)) != 0) {
    close_socket(s);
    return -1;
  }
#ifdef _WIN32
  const DWORD wait = 500;
#else
  const timeval wait{0, 500000};
#endif
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&wait), sizeof(wait));
  char byte = 0;            // too short for RTPS: Cyclone DDS drops it
  if (send(s, &byte, 1, 0) != 1) {
    close_socket(s);
    return -1;
  }
  const auto got = recv(s, &byte, 1, 0);
#ifdef _WIN32
  const bool refused = got < 0 && WSAGetLastError() == WSAECONNRESET;
#else
  const bool refused = got < 0 && errno == ECONNREFUSED;
#endif
  close_socket(s);
  return refused ? 0 : 1;
}

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);     // starts Winsock as well
  auto node = std::make_shared<rclcpp::Node>("loopback_ports_test");
  const char * domain = std::getenv("ROS_DOMAIN_ID");
  // The port numbers of the DDS standard, first participant of the domain.
  const int meta = 7400 + 250 * (domain ? std::atoi(domain) : 0) + 10;

  int failures = 0;
  const auto expect = [&](const char * address, int port, int wanted) {
      const int found = listens(address, port);
      std::printf("%s:%d  %s\n", address, port,
        found < 0 ? "no answer" : found ? "listens" : "closed");
      failures += found != wanted;
    };
  expect("127.0.0.1", meta + 100, 0);           // the probe sees a closed port
  for (const int port : {meta, meta + 1}) {
    expect("127.0.0.1", port, 1);
    expect("127.0.0.2", port, 0);
  }
  rclcpp::shutdown();
  std::printf("loopback_ports_test: %s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
