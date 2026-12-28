// osc_bridge.cpp — "roc osc": Open Sound Control over UDP <-> ROS topics.
//
// The bridge listens for OSC on one UDP port (11010), on the loopback
// interface unless --any-interface is given.
//
// ── from an application to ROS ────────────────────────────────────────────
//
//   /any/address v1 v2 ...           publish on the topic /any/address
//   /roc/pub <topic> <type> v1 ...   the same, with the message type stated
//
// The type of a topic is, in this order: the one stated; the one given with
// --type; the one other nodes use for the topic; the one an application
// stated when it asked for the topic; or it follows from the values:
//
//   only numbers (or nothing)   std_msgs/msg/Float64MultiArray
//   exactly one text            std_msgs/msg/String
//   anything else               roc_interfaces/msg/Osc
//
// except under the prefix of a peer (below), where it is always
// roc_interfaces/msg/Osc: there a question and its answer share an address
// and seldom have the same shape.
//
// For every other type the values fill the fields of the message in the
// order the type declares them (fields.hpp has the rules).  A topic keeps
// the type of its first message.
//
// ── from ROS to an application ────────────────────────────────────────────
//
//   /roc/sub <topic> [port] [type]   send me this topic
//   /roc/unsub <topic> [port]        stop
//
// The messages go to the address the request came from, to `port` or else
// to the port it came from, as OSC messages whose address is the topic
// name and whose arguments are the fields of the ROS message.  A request
// lasts --lease seconds (6); an application repeats it to keep it alive, so
// nothing is sent for long to a program that has gone.
//
// ── peers ─────────────────────────────────────────────────────────────────
//
//   --peer <prefix>=<host>:<port>[,<listen port>]
//   --live     the same as  --peer /live=127.0.0.1:11000,11001  (AbletonOSC)
//
// A peer is a program with a fixed OSC port that knows nothing about ROC.
// Every ROS topic under the prefix goes to it, with the topic name as the
// OSC address.  What the peer sends to the listen port is published on the
// topic named by its address.  A peer is never sent what it sent itself, so
// a question and its answer can share a topic.
//
// ── between OSC programs ──────────────────────────────────────────────────
//
// What one OSC program publishes also reaches the others, with only the
// bridge running:
//
//   - a topic outside every peer prefix is a plain topic: every application
//     that asked for it gets it, the sender too, as on a ROS graph;
//   - under a peer's prefix the addresses are that peer's protocol: what an
//     application or a ROS node publishes there goes to the peer, and
//     applications that asked for the topic get what the peer says.  They do
//     not get each other's questions.
//
// On the ROS side a topic under a prefix carries both directions.
//
// ── other ─────────────────────────────────────────────────────────────────
//
//   /roc/ping      answered with  /roc/pong <ROC version> <domain>
//   /roc/topics    answered with  /roc/topics <name> <type> <name> <type> ...
//   /roc/error     what the bridge sends back when it cannot use a message
//
// Two threads: the main thread reads the sockets and publishes; an executor
// thread delivers ROS messages, which are sent as OSC from there.  The table
// of outgoing topics is the only state they share.

#include "osc_bridge.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "rclcpp/generic_publisher.hpp"
#include "rclcpp/generic_subscription.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp/serialization.hpp"
#include "roc_interfaces/msg/osc.hpp"

#include "fields.hpp"
#include "osc.hpp"
#include "typesupport.hpp"

#ifndef ROC_VERSION
#define ROC_VERSION "unknown"
#endif

using namespace std::chrono_literals;

namespace roc
{
namespace tool
{

namespace
{

using Clock = std::chrono::steady_clock;

const char kOscType[] = "roc_interfaces/msg/Osc";
const char kNumbersType[] = "std_msgs/msg/Float64MultiArray";
const char kTextType[] = "std_msgs/msg/String";

constexpr uint16_t kDefaultPort = 11010;
constexpr size_t kMaxValues = 4096;         // values in one outgoing message
constexpr size_t kMaxTopics = 512;          // in each direction
constexpr size_t kMaxDestinations = 32;     // applications listening to one topic
constexpr size_t kMaxPending = 16;          // messages kept for a first subscriber
constexpr size_t kMaxTopicLength = 255;
const auto kPendingAge = 2s;
const auto kRetryAfter = 5s;                // a subscription that could not be made
const auto kTickPeriod = 100ms;
constexpr int kMaxErrorsPerTick = 5;

struct PeerSpec
{
  std::string prefix;       // "/live"
  std::string host;
  uint16_t send_port = 0;
  uint16_t listen_port = 0; // 0: the peer never sends anything back
};

struct Options
{
  uint16_t port = kDefaultPort;
  bool any_interface = false;
  double lease = 6.0;
  bool wide_floats = false;
  bool allow_quit = false;
  bool verbose = false;
  std::vector<PeerSpec> peers;
  std::map<std::string, std::string> types;   // topic -> type, from --type
};

void log(const char * format, ...)
{
  std::va_list arguments;
  va_start(arguments, format);
  std::fprintf(stderr, "roc osc: ");
  std::vfprintf(stderr, format, arguments);
  std::fprintf(stderr, "\n");
  std::fflush(stderr);
  va_end(arguments);
}

bool same_endpoint(const sockaddr_in & a, const sockaddr_in & b)
{
  return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

bool under_prefix(const std::string & topic, const std::string & prefix)
{
  return topic.size() > prefix.size() && topic.compare(0, prefix.size(), prefix) == 0 &&
         topic[prefix.size()] == '/';
}

// Float arrays carry no hint whether a value was meant as a whole number.
// A peer such as AbletonOSC needs whole numbers for indices, and takes them
// for decimal values too, so whole values go out as OSC integers.
bool is_float_array(const std::string & type)
{
  return type == "std_msgs/msg/Float64MultiArray" || type == "std_msgs/msg/Float32MultiArray";
}

void whole_numbers_as_integers(std::vector<osc::Argument> & values)
{
  for (auto & value : values) {
    if (value.type == osc::Argument::Type::Float && std::isfinite(value.f) &&
      value.f == std::nearbyint(value.f) && std::fabs(value.f) < 2147483648.0)
    {
      value = osc::Argument::integer(static_cast<int64_t>(value.f));
    }
  }
}

class Bridge
{
public:
  Bridge(rclcpp::Node::SharedPtr node, Options options)
  : node_(std::move(node)), options_(std::move(options))
  {
  }

  int run()
  {
    if (!main_socket_.open(options_.port, options_.any_interface)) {
      log("cannot listen on UDP port %u (is another roc osc running?)",
        static_cast<unsigned>(options_.port));
      return 1;
    }
    for (const PeerSpec & spec : options_.peers) {
      Peer peer;
      peer.spec = spec;
      if (!osc::make_address(spec.host, spec.send_port, peer.to)) {
        log("'%s' is not an IPv4 address", spec.host.c_str());
        return 1;
      }
      if (spec.listen_port != 0) {
        peer.socket = std::make_unique<osc::UdpSocket>();
        if (!peer.socket->open(spec.listen_port, options_.any_interface)) {
          log("cannot listen on UDP port %u for %s (is another program using it?)",
            static_cast<unsigned>(spec.listen_port), spec.prefix.c_str());
          return 1;
        }
      }
      peers_.push_back(std::move(peer));
    }

    log("ROC %s, domain %zu", ROC_VERSION,
      rclcpp::contexts::get_global_default_context()->get_domain_id());
    log("listening for OSC on %s:%u (UDP)", options_.any_interface ? "0.0.0.0" : "127.0.0.1",
      static_cast<unsigned>(main_socket_.port()));
    if (options_.any_interface) {
      log("warning: every machine that can reach this port can publish on this graph");
    }
    for (const Peer & peer : peers_) {
      if (peer.spec.listen_port != 0) {
        log("peer %s: topics go to %s, its messages arrive on port %u",
          peer.spec.prefix.c_str(), osc::to_text(peer.to).c_str(),
          static_cast<unsigned>(peer.spec.listen_port));
      } else {
        log("peer %s: topics go to %s", peer.spec.prefix.c_str(), osc::to_text(peer.to).c_str());
      }
    }

    rclcpp::executors::SingleThreadedExecutor executor;
    executor.add_node(node_);
    // Stops and joins the executor thread however this function is left.
    struct Spinner
    {
      explicit Spinner(rclcpp::executors::SingleThreadedExecutor & executor_)
      : executor(executor_), thread([this] {executor.spin(); done = true;}) {}
      ~Spinner()
      {
        // Repeated: a cancel that comes before spin() has begun is lost.
        while (!done) {
          executor.cancel();
          std::this_thread::sleep_for(1ms);
        }
        thread.join();
      }
      rclcpp::executors::SingleThreadedExecutor & executor;
      std::atomic<bool> done{false};
      std::thread thread;
    };

    std::vector<osc::UdpSocket *> sockets;
    sockets.push_back(&main_socket_);
    for (Peer & peer : peers_) {
      sockets.push_back(peer.socket.get());   // may be null
    }

    {
      Spinner spinner(executor);
      auto next_tick = Clock::now();
      while (rclcpp::ok() && !quit_) {
        const int ready = osc::UdpSocket::wait_any(sockets, has_pending_ ? 10 : 50);
        // Whatever a packet or the graph makes rclcpp throw, the bridge
        // says it once and carries on.
        try {
          if (ready >= 0) {
            // Every socket in turn, so that a busy one cannot keep the
            // others waiting.
            for (size_t n = 0; n < sockets.size(); ++n) {
              if (sockets[n] != nullptr) {
                drain(*sockets[n], static_cast<int>(n) - 1);
              }
            }
          }
          if (Clock::now() >= next_tick) {
            next_tick = Clock::now() + kTickPeriod;
            tick();
          }
          flush_pending();
        } catch (const std::exception & error) {
          warn_once(std::string("error: ") + error.what());
        }
      }
    }

    {
      std::lock_guard<std::mutex> lock(mutex_);
      outs_.clear();
    }
    ins_.clear();
    return 0;
  }

private:
  struct Destination
  {
    sockaddr_in to;
    bool peer = false;              // fixed, never expires
    Clock::time_point expires;
  };

  struct Outbound                   // a ROS topic that goes out as OSC
  {
    std::string wanted_type;        // stated by the application; may be empty
    std::shared_ptr<const TypeInfo> type;
    rclcpp::GenericSubscription::SharedPtr subscription;
    std::vector<Destination> destinations;
    bool failed = false;            // the subscription could not be made
    Clock::time_point failed_at;    // it is tried again kRetryAfter later
  };

  struct Pending
  {
    rclcpp::SerializedMessage message;
    Clock::time_point since;
  };

  struct Inbound                    // a ROS topic the bridge publishes
  {
    std::shared_ptr<const TypeInfo> type;
    rclcpp::GenericPublisher::SharedPtr publisher;
    std::deque<Pending> pending;    // waiting for a first subscriber
  };

  struct Peer
  {
    PeerSpec spec;
    sockaddr_in to;
    std::unique_ptr<osc::UdpSocket> socket;
  };

  // ── small helpers ───────────────────────────────────────────────────────

  void warn_once(const std::string & text)
  {
    {
      std::lock_guard<std::mutex> lock(warned_mutex_);
      if (warned_.size() > 2000 || !warned_.insert(text).second) {
        return;
      }
    }
    log("%s", text.c_str());
  }

  void send(const sockaddr_in & to, const osc::Message & message)
  {
    if (options_.verbose) {
      log("out %s  to %s", message.to_text().c_str(), osc::to_text(to).c_str());
    }
    main_socket_.send(to, message);
  }

  // Tells the application why its message was not used, and the log once.
  void refuse(const sockaddr_in * sender, const std::string & reason)
  {
    // One line: rclcpp's messages come with line breaks and a pointer.
    std::string text;
    for (const char c : reason) {
      const bool space = c == '\n' || c == '\r' || c == '\t' || c == ' ';
      if (!space) {
        text += c;
      } else if (!text.empty() && text.back() != ' ') {
        text += ' ';
      }
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '^')) {
      text.pop_back();
    }
    warn_once(text);
    if (sender != nullptr && errors_this_tick_ < kMaxErrorsPerTick) {
      ++errors_this_tick_;
      osc::Message error("/roc/error");
      error.add(text);
      send(*sender, error);
    }
  }

  static bool valid_topic(const std::string & topic)
  {
    return topic.size() > 1 && topic.size() <= kMaxTopicLength && topic[0] == '/';
  }

  Stamp now_stamp() const
  {
    const int64_t nanoseconds = node_->now().nanoseconds();
    Stamp stamp;
    stamp.sec = static_cast<int32_t>(nanoseconds / 1000000000);
    stamp.nanosec = static_cast<uint32_t>(nanoseconds % 1000000000);
    return stamp;
  }

  // ── sockets -> ROS ──────────────────────────────────────────────────────

  void drain(osc::UdpSocket & socket, int peer_index)
  {
    std::vector<osc::Message> messages;
    sockaddr_in sender;
    for (int n = 0; n < 64; ++n) {
      const int received = socket.receive(messages, 0, &sender);
      if (received == 0) {
        return;
      }
      if (received < 0) {
        warn_once("a packet from " + osc::to_text(sender) + " is not valid OSC; ignored");
        continue;
      }
      for (const osc::Message & message : messages) {
        if (options_.verbose) {
          log("in  %s  from %s", message.to_text().c_str(), osc::to_text(sender).c_str());
        }
        // A peer knows nothing about /roc/error, so it gets no replies.
        const sockaddr_in * reply_to = peer_index < 0 ? &sender : nullptr;
        try {
          if (peer_index < 0 && message.address.compare(0, 5, "/roc/") == 0) {
            control(message, sender);
          } else {
            publish(message.address, "", message.args, reply_to, peer_index);
          }
        } catch (const std::exception & error) {
          refuse(reply_to, message.address + ": " + error.what());
        }
      }
    }
  }

  void control(const osc::Message & message, const sockaddr_in & sender)
  {
    const std::string & command = message.address;
    const auto & args = message.args;
    const bool has_topic = !args.empty() && args[0].type == osc::Argument::Type::String;

    if (command == "/roc/ping") {
      osc::Message pong("/roc/pong");
      pong.add(ROC_VERSION);
      pong.add(static_cast<int64_t>(
          rclcpp::contexts::get_global_default_context()->get_domain_id()));
      send(sender, pong);
    } else if (command == "/roc/pub") {
      if (!has_topic || args.size() < 2 || args[1].type != osc::Argument::Type::String) {
        refuse(&sender, "/roc/pub needs a topic and a type, then the values");
        return;
      }
      publish(args[0].s, args[1].s, std::vector<osc::Argument>(args.begin() + 2, args.end()),
        &sender, -1);
    } else if (command == "/roc/sub" || command == "/roc/unsub") {
      if (!has_topic) {
        refuse(&sender, command + " needs a topic");
        return;
      }
      sockaddr_in to = sender;
      std::string type;
      for (size_t n = 1; n < args.size(); ++n) {
        if (args[n].type == osc::Argument::Type::String) {
          type = args[n].s;
        } else {
          const double port = args[n].number();
          if (port >= 1 && port <= 65535) {
            to.sin_port = htons(static_cast<uint16_t>(port));
          } else if (port != 0) {
            refuse(&sender, command + ": the port goes from 1 to 65535");
            return;
          }
        }
      }
      if (command == "/roc/sub") {
        subscribe(args[0].s, type, to, false, &sender);
      } else {
        unsubscribe(args[0].s, to);
      }
    } else if (command == "/roc/topics") {
      osc::Message reply("/roc/topics");
      size_t bytes = 32;
      for (const auto & entry : node_->get_topic_names_and_types()) {
        const std::string type = entry.second.empty() ? "" : entry.second.front();
        bytes += entry.first.size() + type.size() + 16;
        if (bytes > 60000 || reply.args.size() + 2 > osc::kMaxArguments) {
          break;
        }
        reply.add(entry.first);
        reply.add(type);
      }
      send(sender, reply);
    } else if (command == "/roc/quit" && options_.allow_quit) {
      quit_ = true;
    } else {
      refuse(&sender, "unknown command " + command);
    }
  }

  // The type other nodes publish or subscribe a topic with.  Empty if no
  // other node has the topic.  Main thread.
  //
  // The bridge's own publisher and subscription are left out: one endpoint of
  // each, with the bridge's node name and the type the bridge uses.  The name
  // alone would not do, because a second roc osc is a node of the same name,
  // and what it publishes has a type worth knowing.
  std::string type_of_others(const std::string & topic)
  {
    std::string own_published;
    std::string own_subscribed;
    const auto own = ins_.find(topic);
    if (own != ins_.end()) {
      own_published = own->second.type->name;
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = outs_.find(topic);
      if (found != outs_.end() && found->second->subscription && found->second->type) {
        own_subscribed = found->second->type->name;
      }
    }
    const std::string name = node_->get_name();
    const std::string name_space = node_->get_namespace();
    std::set<std::string> types;
    std::string first;
    const auto collect = [&](
      const std::vector<rclcpp::TopicEndpointInfo> & endpoints, std::string own_type) {
        for (const auto & endpoint : endpoints) {
          if (!own_type.empty() && endpoint.topic_type() == own_type &&
            endpoint.node_name() == name && endpoint.node_namespace() == name_space)
          {
            own_type.clear();   // that one is the bridge's own
            continue;
          }
          if (types.insert(endpoint.topic_type()).second && first.empty()) {
            first = endpoint.topic_type();
          }
        }
      };
    collect(node_->get_publishers_info_by_topic(topic), own_published);
    collect(node_->get_subscriptions_info_by_topic(topic), own_subscribed);
    if (types.size() > 1) {
      warn_once(topic + " is used with more than one type; taking " + first);
    }
    return first;
  }

  bool under_a_peer(const std::string & topic) const
  {
    for (const Peer & peer : peers_) {
      if (under_prefix(topic, peer.spec.prefix)) {
        return true;
      }
    }
    return false;
  }

  // The type a topic gets when nothing states it.
  std::string type_from_values(
    const std::string & topic, const std::vector<osc::Argument> & values) const
  {
    if (under_a_peer(topic)) {
      return kOscType;
    }
    size_t texts = 0;
    for (const auto & value : values) {
      texts += value.type == osc::Argument::Type::String ? 1 : 0;
    }
    if (texts == 0) {
      return kNumbersType;
    }
    return values.size() == 1 ? kTextType : kOscType;
  }

  Inbound * inbound(
    const std::string & topic, const std::string & stated_type,
    const std::vector<osc::Argument> & values, const sockaddr_in * sender)
  {
    const auto found = ins_.find(topic);
    if (found != ins_.end()) {
      if (!stated_type.empty() && stated_type != found->second.type->name) {
        refuse(sender, topic + " is published as " + found->second.type->name + ", not " +
          stated_type);
        return nullptr;
      }
      return &found->second;
    }
    if (!valid_topic(topic)) {
      refuse(sender, "'" + topic + "' cannot be a topic name");
      return nullptr;
    }
    if (ins_.size() >= kMaxTopics) {
      refuse(sender, "too many topics; " + topic + " is not published");
      return nullptr;
    }

    std::string type_name = stated_type;
    if (type_name.empty()) {
      const auto given = options_.types.find(topic);
      if (given != options_.types.end()) {
        type_name = given->second;
      }
    }
    Inbound entry;
    try {
      // Asking the graph about a name ROS does not accept throws, like
      // creating the publisher would.
      if (type_name.empty()) {
        type_name = type_of_others(topic);
      }
      if (type_name.empty()) {
        // The type an application stated when it asked for the topic, if
        // that one could be used.
        std::lock_guard<std::mutex> lock(mutex_);
        const auto asked = outs_.find(topic);
        if (asked != outs_.end() && !asked->second->failed) {
          type_name = asked->second->type ? asked->second->type->name : asked->second->wanted_type;
        }
      }
      if (type_name.empty()) {
        type_name = type_from_values(topic, values);
      }
      entry.type = load_type(type_name);
      rclcpp::PublisherOptionsWithAllocator<std::allocator<void>> publisher_options;
      entry.publisher = std::make_shared<rclcpp::GenericPublisher>(
        node_->get_node_base_interface().get(), entry.type->cpp_library,
        topic, entry.type->name, rclcpp::QoS(10), publisher_options);
      node_->get_node_topics_interface()->add_publisher(entry.publisher, nullptr);
    } catch (const std::exception & error) {
      refuse(sender, topic + ": " + error.what());
      return nullptr;
    }
    if (options_.verbose) {
      log("publishing %s as %s", topic.c_str(), entry.type->name.c_str());
    }
    return &ins_.emplace(topic, std::move(entry)).first->second;
  }

  // from_peer is the index of the peer the message came from, or -1.
  void publish(
    const std::string & topic, const std::string & stated_type,
    const std::vector<osc::Argument> & values, const sockaddr_in * sender, int from_peer)
  {
    Inbound * entry = inbound(topic, stated_type, values, sender);
    if (entry == nullptr) {
      return;
    }
    rclcpp::SerializedMessage serialized;
    try {
      MessageBuffer buffer(entry->type->members);
      if (entry->type->name == kOscType) {
        auto * message = static_cast<roc_interfaces::msg::Osc *>(buffer.get());
        for (const auto & value : values) {
          if (value.type == osc::Argument::Type::String) {
            message->types += 's';
            message->strings.push_back(value.s);
          } else {
            message->types += value.type == osc::Argument::Type::Int ? 'i' : 'f';
            message->numbers.push_back(value.number());
          }
        }
      } else {
        const std::string reason =
          fill_fields(entry->type->members, buffer.get(), values, now_stamp());
        if (!reason.empty()) {
          refuse(sender, topic + " (" + entry->type->name + "): " + reason);
          return;
        }
      }
      rclcpp::SerializationBase serialization(entry->type->introspection);
      serialization.serialize_message(buffer.get(), &serialized);

      // The other OSC programs get it from here: the bridge does not hear
      // its own publications, or a peer's answer would return to the peer.
      send_message(topic, *entry->type, buffer.get(), osc_destinations(topic, from_peer));
    } catch (const std::exception & error) {
      refuse(sender, topic + ": " + error.what());
      return;
    }

    // A subscriber that is still being discovered would miss this message,
    // which for a one-off command means it never happens.  Until the first
    // subscriber is there the newest messages wait, for at most two seconds.
    try {
      if (entry->pending.empty() && entry->publisher->get_subscription_count() > 0) {
        entry->publisher->publish(serialized);
        return;
      }
    } catch (const std::exception & error) {
      warn_once(topic + ": " + error.what());
      return;
    }
    if (entry->pending.size() >= kMaxPending) {
      entry->pending.pop_front();
    }
    entry->pending.push_back(Pending{std::move(serialized), Clock::now()});
    has_pending_ = true;
  }

  void flush_pending()
  {
    if (!has_pending_) {
      return;
    }
    bool any = false;
    const auto now = Clock::now();
    for (auto & item : ins_) {
      Inbound & entry = item.second;
      while (!entry.pending.empty() && now - entry.pending.front().since > kPendingAge) {
        entry.pending.pop_front();
      }
      if (entry.pending.empty()) {
        continue;
      }
      try {
        if (entry.publisher->get_subscription_count() > 0) {
          for (const Pending & waiting : entry.pending) {
            entry.publisher->publish(waiting.message);
          }
          entry.pending.clear();
          continue;
        }
      } catch (const std::exception & error) {
        warn_once(item.first + ": " + error.what());
        entry.pending.clear();
        continue;
      }
      any = true;
    }
    has_pending_ = any;
  }

  // ── ROS -> sockets ──────────────────────────────────────────────────────

  void subscribe(
    const std::string & topic, const std::string & type, const sockaddr_in & to, bool peer,
    const sockaddr_in * sender)
  {
    if (!valid_topic(topic)) {
      refuse(sender, "'" + topic + "' cannot be a topic name");
      return;
    }
    bool connect = false;
    std::string problem;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      auto found = outs_.find(topic);
      if (found == outs_.end()) {
        if (outs_.size() >= kMaxTopics) {
          problem = "too many topics; " + topic + " is not sent";
        } else {
          found = outs_.emplace(topic, std::make_shared<Outbound>()).first;
          found->second->wanted_type = type;
        }
      }
      if (found != outs_.end()) {
        Outbound & out = *found->second;
        if (!out.subscription && type != out.wanted_type &&
          (out.failed || out.wanted_type.empty()))
        {
          // Still waiting for a type, or the last one could not be used:
          // what is asked for now is what to try.
          out.wanted_type = type;
          out.failed = false;
        }
        const std::string current = out.type ? out.type->name : out.wanted_type;
        const auto expires =
          Clock::now() + std::chrono::milliseconds(static_cast<long long>(options_.lease * 1000));
        auto existing = std::find_if(
          out.destinations.begin(), out.destinations.end(),
          [&to](const Destination & d) {return same_endpoint(d.to, to);});
        if (!type.empty() && !current.empty() && type != current) {
          // Values in another shape than the one asked for help nobody.
          problem = topic + " is sent as " + current + ", not as " + type;
        } else if (existing != out.destinations.end()) {
          existing->expires = expires;
          existing->peer = existing->peer || peer;
        } else if (out.destinations.size() < kMaxDestinations) {
          Destination destination;
          destination.to = to;
          destination.peer = peer;
          destination.expires = expires;
          out.destinations.push_back(destination);
        } else {
          problem = "too many listeners; " + topic + " is not sent to another one";
        }
        connect = problem.empty() && !out.subscription && !out.failed;
        if (out.destinations.empty()) {
          outs_.erase(found);     // made for a request that was refused
        }
      }
    }
    if (!problem.empty()) {
      refuse(sender, problem);
    } else if (connect) {
      connect_outbound(topic, sender);
    }
  }

  void unsubscribe(const std::string & topic, const sockaddr_in & to)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = outs_.find(topic);
    if (found == outs_.end()) {
      return;
    }
    auto & destinations = found->second->destinations;
    destinations.erase(
      std::remove_if(
        destinations.begin(), destinations.end(),
        [&to](const Destination & d) {return !d.peer && same_endpoint(d.to, to);}),
      destinations.end());
  }

  // Creates the subscription of an outgoing topic once its type is known:
  // stated by the application, or the one the topic has on the graph.
  void connect_outbound(const std::string & topic, const sockaddr_in * sender)
  {
    std::string type_name;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = outs_.find(topic);
      if (found == outs_.end() || found->second->subscription || found->second->failed) {
        return;
      }
      type_name = found->second->wanted_type;
    }
    std::shared_ptr<const TypeInfo> type;
    rclcpp::GenericSubscription::SharedPtr subscription;
    std::string failure;
    try {
      if (type_name.empty()) {
        type_name = type_of_others(topic);
      }
      if (type_name.empty()) {
        // No other node has the topic yet; tick() tries again.  Until then
        // there is nothing to subscribe to: what the bridge publishes here
        // itself reaches the applications directly (osc_destinations), and a
        // subscription with the bridge's own type would miss a node that
        // comes later with another one.
        return;
      }
      type = load_type(type_name);

      // Match what the publishers offer, so that best-effort sensor topics
      // and latched topics both come through.
      rclcpp::QoS qos(10);
      bool all_reliable = true;
      bool all_latched = true;
      const auto publishers = node_->get_publishers_info_by_topic(topic);
      for (const auto & publisher : publishers) {
        const auto & profile = publisher.qos_profile().get_rmw_qos_profile();
        all_reliable = all_reliable && profile.reliability == RMW_QOS_POLICY_RELIABILITY_RELIABLE;
        all_latched = all_latched && profile.durability == RMW_QOS_POLICY_DURABILITY_TRANSIENT_LOCAL;
      }
      if (!all_reliable) {
        qos.best_effort();
      }
      if (!publishers.empty() && all_latched) {
        qos.transient_local();
      }

      rclcpp::SubscriptionOptionsWithAllocator<std::allocator<void>> subscription_options;
      // What the bridge publishes itself never comes back to it.
      subscription_options.ignore_local_publications = true;
      rclcpp::AnySubscriptionCallback<rclcpp::SerializedMessage, std::allocator<void>> callback(
        *subscription_options.get_allocator());
      callback.set(
        [this, topic](std::shared_ptr<rclcpp::SerializedMessage> serialized) {
          on_ros_message(topic, serialized);
        });
      subscription = std::make_shared<rclcpp::GenericSubscription>(
        node_->get_node_base_interface().get(), type->cpp_library,
        topic, type->name, qos, callback, subscription_options);
      node_->get_node_topics_interface()->add_subscription(subscription, nullptr);
    } catch (const std::exception & error) {
      failure = topic + ": " + error.what();
    }

    // Whoever waits for the topic hears why it does not come: the one who
    // asked just now, and the ones who asked before the topic existed.
    std::vector<sockaddr_in> listeners;
    if (sender != nullptr) {
      listeners.push_back(*sender);
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = outs_.find(topic);
      if (found != outs_.end()) {
        if (failure.empty()) {
          found->second->type = type;
          found->second->subscription = subscription;
        } else {
          found->second->failed = true;
          found->second->failed_at = Clock::now();
          for (const Destination & destination : found->second->destinations) {
            if (!destination.peer &&
              (sender == nullptr || !same_endpoint(destination.to, *sender)))
            {
              listeners.push_back(destination.to);
            }
          }
        }
      }
    }
    if (!failure.empty()) {
      if (listeners.empty()) {
        refuse(nullptr, failure);
      }
      for (const sockaddr_in & listener : listeners) {
        refuse(&listener, failure);
      }
    } else if (options_.verbose) {
      log("subscribed to %s (%s)", topic.c_str(), type_name.c_str());
    }
  }

  // Where a message the bridge itself publishes goes on the OSC side: to
  // the peer whose prefix it is under, unless it came from that peer, and
  // to the applications that asked for the topic.  Under a peer's prefix
  // the applications only get what the peer said (see the top of the file).
  std::vector<Destination> osc_destinations(const std::string & topic, int from_peer)
  {
    std::vector<Destination> destinations;
    if (from_peer >= 0 || !under_a_peer(topic)) {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = outs_.find(topic);
      if (found != outs_.end()) {
        for (const Destination & destination : found->second->destinations) {
          if (!destination.peer) {
            destinations.push_back(destination);
          }
        }
      }
    }
    for (size_t n = 0; n < peers_.size(); ++n) {
      if (static_cast<int>(n) != from_peer && under_prefix(topic, peers_[n].spec.prefix)) {
        Destination destination;
        destination.to = peers_[n].to;
        destination.peer = true;
        destinations.push_back(destination);
      }
    }
    return destinations;
  }

  // Executor thread: a message from another node.
  void on_ros_message(
    const std::string & topic, const std::shared_ptr<rclcpp::SerializedMessage> & serialized)
  {
    std::shared_ptr<const TypeInfo> type;
    std::vector<Destination> destinations;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = outs_.find(topic);
      if (found == outs_.end() || !found->second->type) {
        return;
      }
      type = found->second->type;
      destinations = found->second->destinations;
    }
    // Under a peer's prefix a ROS node talks to the peer, not to the
    // applications listening for the peer's answers.
    if (under_a_peer(topic)) {
      destinations.erase(
        std::remove_if(
          destinations.begin(), destinations.end(),
          [](const Destination & d) {return !d.peer;}),
        destinations.end());
    }
    if (destinations.empty()) {
      return;
    }
    try {
      MessageBuffer buffer(type->members);
      rclcpp::SerializationBase serialization(type->introspection);
      serialization.deserialize_message(serialized.get(), buffer.get());
      send_message(topic, *type, buffer.get(), destinations);
    } catch (const std::exception & error) {
      warn_once(topic + ": " + error.what());
    }
  }

  // Sends one ROS message as OSC.  Called from both threads.
  void send_message(
    const std::string & topic, const TypeInfo & type, const void * ros_message,
    const std::vector<Destination> & destinations)
  {
    if (destinations.empty()) {
      return;
    }
    osc::Message message(topic);
    std::string peer_address = topic;
    if (type.name == kOscType) {
      const auto * carried = static_cast<const roc_interfaces::msg::Osc *>(ros_message);
      size_t number = 0;
      size_t text = 0;
      for (const char letter : carried->types) {
        if (message.args.size() >= kMaxValues) {
          break;
        }
        if (letter == 's' && text < carried->strings.size()) {
          message.args.push_back(osc::Argument::text(carried->strings[text++]));
        } else if ((letter == 'i' || letter == 'f') && number < carried->numbers.size()) {
          const double value = carried->numbers[number++];
          if (letter == 'i' && std::isfinite(value) && std::fabs(value) < 9.0e18) {
            message.args.push_back(osc::Argument::integer(std::llround(value)));
          } else {
            message.args.push_back(osc::Argument::real(value, options_.wide_floats));
          }
        }
      }
      // A peer gets the address the message names; an application that
      // asked for this topic gets the topic name it asked for.
      if (carried->address.size() > 1 && carried->address[0] == '/') {
        peer_address = carried->address;
      }
    } else if (!read_fields(
        type.members, ros_message, message.args, kMaxValues, options_.wide_floats))
    {
      warn_once(topic + ": a message has more than " + std::to_string(kMaxValues) +
        " values; such messages are not sent");
      return;
    }

    const std::vector<uint8_t> plain = osc::encode(message);
    if (plain.size() > osc::kMaxDatagram) {
      warn_once(topic + ": a message does not fit a UDP packet; such messages are not sent");
      return;
    }
    std::vector<uint8_t> for_peers;
    const auto now = Clock::now();
    for (const Destination & destination : destinations) {
      if (!destination.peer) {
        if (destination.expires < now) {
          continue;
        }
        if (options_.verbose) {
          log("out %s  to %s", message.to_text().c_str(), osc::to_text(destination.to).c_str());
        }
        main_socket_.send(destination.to, plain);
        continue;
      }
      if (for_peers.empty()) {
        osc::Message adapted = message;
        adapted.address = peer_address;
        if (is_float_array(type.name)) {
          whole_numbers_as_integers(adapted.args);
        }
        for_peers = osc::encode(adapted);
        if (options_.verbose) {
          log("out %s  to %s", adapted.to_text().c_str(), osc::to_text(destination.to).c_str());
        }
      }
      main_socket_.send(destination.to, for_peers);
    }
  }

  // ── housekeeping, ten times a second ────────────────────────────────────

  void tick()
  {
    errors_this_tick_ = 0;
    const auto graph = node_->get_topic_names_and_types();

    // Topics under a peer's prefix go to that peer, as long as somebody
    // other than the bridge publishes them.
    for (const Peer & peer : peers_) {
      for (const auto & entry : graph) {
        const std::string & topic = entry.first;
        if (!under_prefix(topic, peer.spec.prefix)) {
          continue;
        }
        const size_t publishers = node_->count_publishers(topic);
        const size_t own = ins_.count(topic);
        if (publishers <= own) {
          continue;
        }
        subscribe(topic, "", peer.to, true, nullptr);
      }
    }

    // Leases that ran out; topics nobody listens to any more.
    std::vector<std::string> waiting;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto now = Clock::now();
      for (auto item = outs_.begin(); item != outs_.end(); ) {
        auto & destinations = item->second->destinations;
        destinations.erase(
          std::remove_if(
            destinations.begin(), destinations.end(),
            [&now](const Destination & d) {return !d.peer && d.expires < now;}),
          destinations.end());
        if (destinations.empty()) {
          item = outs_.erase(item);
          continue;
        }
        // What went wrong may have gone: the node with the type this ROC
        // does not have, for one.
        if (item->second->failed && now - item->second->failed_at > kRetryAfter) {
          item->second->failed = false;
        }
        if (!item->second->subscription && !item->second->failed) {
          waiting.push_back(item->first);
        }
        ++item;
      }
    }
    // Topics that were asked for before they existed, or that failed.
    for (const std::string & topic : waiting) {
      connect_outbound(topic, nullptr);
    }
  }

  rclcpp::Node::SharedPtr node_;
  Options options_;
  osc::UdpSocket main_socket_;
  std::vector<Peer> peers_;

  std::map<std::string, Inbound> ins_;                      // main thread only
  bool has_pending_ = false;
  int errors_this_tick_ = 0;
  std::atomic<bool> quit_{false};

  std::mutex mutex_;                                        // guards outs_
  std::map<std::string, std::shared_ptr<Outbound>> outs_;

  std::mutex warned_mutex_;
  std::set<std::string> warned_;
};

// ── command line ──────────────────────────────────────────────────────────

bool parse_port(const std::string & text, uint16_t & port)
{
  char * end = nullptr;
  const long value = std::strtol(text.c_str(), &end, 10);
  if (text.empty() || *end != '\0' || value < 1 || value > 65535) {
    return false;
  }
  port = static_cast<uint16_t>(value);
  return true;
}

// "/live=127.0.0.1:11000,11001"
bool parse_peer(const std::string & text, PeerSpec & peer)
{
  const size_t equals = text.find('=');
  const size_t colon = text.rfind(':');
  if (equals == std::string::npos || colon == std::string::npos || colon < equals) {
    return false;
  }
  peer.prefix = text.substr(0, equals);
  peer.host = text.substr(equals + 1, colon - equals - 1);
  const std::string ports = text.substr(colon + 1);
  const size_t comma = ports.find(',');
  if (peer.prefix.size() < 2 || peer.prefix[0] != '/' || peer.prefix.back() == '/' ||
    peer.host.empty() || !parse_port(ports.substr(0, comma), peer.send_port))
  {
    return false;
  }
  if (comma != std::string::npos && !parse_port(ports.substr(comma + 1), peer.listen_port)) {
    return false;
  }
  if (peer.host == "localhost") {
    peer.host = "127.0.0.1";
  }
  return true;
}

}  // namespace

void osc_usage()
{
  std::fprintf(
    stderr,
    "usage: roc osc [options]\n"
    "  Open Sound Control over UDP to and from ROS topics, on this machine.\n"
    "  An application sends OSC to port 11010; the address is the topic.\n"
    "  It gets a topic by sending  /roc/sub <topic>  every few seconds.\n"
    "options:\n"
    "  --port <n>                 UDP port to listen on (default 11010)\n"
    "  --live                     also talk to Ableton Live through AbletonOSC:\n"
    "                             topics under /live go to port 11000, what Live\n"
    "                             sends to port 11001 is published\n"
    "  --peer <prefix>=<host>:<port>[,<listen port>]\n"
    "                             the same for any other OSC program\n"
    "  --type <topic>=<type>      message type of a topic applications publish\n"
    "  --lease <seconds>          how long a /roc/sub lasts (default 6)\n"
    "  --double                   send 64 bit fields as OSC 'd' instead of 'f'\n"
    "  --any-interface            listen on the network, not only on this machine;\n"
    "                             there is no authentication\n"
    "  -v                         log every message\n");
}

int run_osc_bridge(const std::vector<std::string> & arguments)
{
  Options options;
  for (size_t i = 0; i < arguments.size(); ++i) {
    const std::string & argument = arguments[i];
    const bool has_value = i + 1 < arguments.size();
    if (argument == "--port" && has_value) {
      if (!parse_port(arguments[++i], options.port)) {
        std::fprintf(stderr, "roc osc: '%s' is not a port\n", arguments[i].c_str());
        return 2;
      }
    } else if (argument == "--live") {
      PeerSpec live;
      live.prefix = "/live";
      live.host = "127.0.0.1";
      live.send_port = 11000;
      live.listen_port = 11001;
      options.peers.push_back(live);
    } else if (argument == "--peer" && has_value) {
      PeerSpec peer;
      if (!parse_peer(arguments[++i], peer)) {
        std::fprintf(
          stderr, "roc osc: '%s' is not <prefix>=<host>:<port>[,<listen port>]\n",
          arguments[i].c_str());
        return 2;
      }
      options.peers.push_back(peer);
    } else if (argument == "--type" && has_value) {
      const std::string & text = arguments[++i];
      const size_t equals = text.find('=');
      if (equals == std::string::npos || equals == 0 || equals + 1 >= text.size()) {
        std::fprintf(stderr, "roc osc: '%s' is not <topic>=<type>\n", text.c_str());
        return 2;
      }
      options.types[text.substr(0, equals)] = text.substr(equals + 1);
    } else if (argument == "--lease" && has_value) {
      char * end = nullptr;
      options.lease = std::strtod(arguments[++i].c_str(), &end);
      if (*end != '\0' || !(options.lease >= 0.1) || options.lease > 86400) {
        std::fprintf(stderr, "roc osc: the lease goes from 0.1 to 86400 seconds\n");
        return 2;
      }
    } else if (argument == "--double") {
      options.wide_floats = true;
    } else if (argument == "--any-interface") {
      options.any_interface = true;
    } else if (argument == "--allow-quit") {
      options.allow_quit = true;        // for the tests: /roc/quit ends the program
    } else if (argument == "-v" || argument == "--verbose") {
      options.verbose = true;
    } else if (argument == "-h" || argument == "--help") {
      osc_usage();
      return 0;
    } else {
      std::fprintf(stderr, "roc osc: do not understand '%s'\n", argument.c_str());
      osc_usage();
      return 2;
    }
  }

  // The types given with --type must exist; better to hear it now.
  for (const auto & entry : options.types) {
    try {
      load_type(entry.second);
    } catch (const std::exception & error) {
      std::fprintf(stderr, "roc osc: %s\n", error.what());
      return 2;
    }
  }

  auto node = std::make_shared<rclcpp::Node>("roc_osc");
  Bridge bridge(node, std::move(options));
  return bridge.run();
}

}  // namespace tool
}  // namespace roc
