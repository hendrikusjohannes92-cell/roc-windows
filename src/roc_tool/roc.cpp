// roc — a small command line tool for a ROC graph.
//
//   roc doctor                      settings of this process and a self test
//   roc node list                   nodes on the graph
//   roc topic list                  topics, their types, publishers, subscribers
//   roc topic echo <topic> [type]   print messages as they arrive
//   roc topic pub <topic> <text>    publish a std_msgs/msg/String once a second
//   roc service list                services and their types
//   roc osc [options]               Open Sound Control <-> topics (osc_bridge.cpp)
//   roc printer --simulate          a live path to a 3D printer (printer_node.cpp)
//
// It is an ordinary node, so it sees what any node in the same domain and
// discovery range sees, stock ROS 2 nodes included.  "echo" prints any
// message type ROC ships type support for.
//
// Options:  -n <count>   echo, pub: stop after this many messages
//           -w <seconds> list, doctor: how long to look at the graph (2)

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "rcl/context.h"
#include "rcl/discovery_options.h"
#include "rcl/init_options.h"
#include "rclcpp/generic_subscription.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp/serialization.hpp"
#include "rclcpp/typesupport_helpers.hpp"
#include "rcpputils/shared_library.hpp"
#include "rcutils/env.h"
#include "rmw/rmw.h"
#include "rosidl_runtime_cpp/message_initialization.hpp"
#include "rosidl_typesupport_introspection_cpp/field_types.hpp"
#include "rosidl_typesupport_introspection_cpp/message_introspection.hpp"
#include "std_msgs/msg/string.hpp"

#include "osc_bridge.hpp"
#include "printer_node.hpp"
#include "typesupport.hpp"

#ifndef ROC_VERSION
#define ROC_VERSION "unknown"
#endif

using namespace std::chrono_literals;
using rosidl_typesupport_introspection_cpp::MessageMember;
using rosidl_typesupport_introspection_cpp::MessageMembers;
using roc::tool::load_typesupport;

namespace
{

// ── printing a message through its introspection type support ─────────────

const size_t kMaxElements = 32;    // longer arrays are cut, with a note

void print_message(const MessageMembers * members, const void * message, int indent);

// One value of a primitive type, read from memory that holds that type.
void print_primitive(uint8_t type_id, const void * value)
{
  namespace t = rosidl_typesupport_introspection_cpp;
  switch (type_id) {
    case t::ROS_TYPE_BOOLEAN: std::printf("%s", *static_cast<const bool *>(value) ? "true" : "false"); break;
    case t::ROS_TYPE_OCTET:
    case t::ROS_TYPE_UINT8: std::printf("%u", static_cast<unsigned>(*static_cast<const uint8_t *>(value))); break;
    case t::ROS_TYPE_CHAR:
    case t::ROS_TYPE_INT8: std::printf("%d", static_cast<int>(*static_cast<const int8_t *>(value))); break;
    case t::ROS_TYPE_UINT16: std::printf("%u", static_cast<unsigned>(*static_cast<const uint16_t *>(value))); break;
    case t::ROS_TYPE_INT16: std::printf("%d", static_cast<int>(*static_cast<const int16_t *>(value))); break;
    case t::ROS_TYPE_WCHAR: std::printf("%u", static_cast<unsigned>(*static_cast<const char16_t *>(value))); break;
    case t::ROS_TYPE_UINT32: std::printf("%lu", static_cast<unsigned long>(*static_cast<const uint32_t *>(value))); break;
    case t::ROS_TYPE_INT32: std::printf("%ld", static_cast<long>(*static_cast<const int32_t *>(value))); break;
    case t::ROS_TYPE_UINT64: std::printf("%llu", static_cast<unsigned long long>(*static_cast<const uint64_t *>(value))); break;
    case t::ROS_TYPE_INT64: std::printf("%lld", static_cast<long long>(*static_cast<const int64_t *>(value))); break;
    case t::ROS_TYPE_FLOAT: std::printf("%.9g", static_cast<double>(*static_cast<const float *>(value))); break;
    case t::ROS_TYPE_DOUBLE: std::printf("%.17g", *static_cast<const double *>(value)); break;
    case t::ROS_TYPE_LONG_DOUBLE: std::printf("%.17Lg", *static_cast<const long double *>(value)); break;
    default: std::printf("?"); break;
  }
}

void print_string(const std::string & text)
{
  std::printf("\"");
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      std::printf("\\%c", c);
    } else if (c == '\n') {
      std::printf("\\n");
    } else if (static_cast<unsigned char>(c) < 0x20) {
      std::printf("\\x%02x", static_cast<unsigned>(static_cast<unsigned char>(c)));
    } else {
      std::printf("%c", c);
    }
  }
  std::printf("\"");
}

void print_wstring(const std::u16string & text)
{
  // Plain ASCII as is, everything else as \uXXXX.
  std::printf("\"");
  for (const char16_t c : text) {
    if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') {
      std::printf("%c", static_cast<char>(c));
    } else {
      std::printf("\\u%04x", static_cast<unsigned>(c));
    }
  }
  std::printf("\"");
}

// A single (non-array) value at `value`.
void print_value(const MessageMember & member, const void * value, int indent)
{
  namespace t = rosidl_typesupport_introspection_cpp;
  if (member.type_id_ == t::ROS_TYPE_MESSAGE) {
    std::printf("\n");
    print_message(static_cast<const MessageMembers *>(member.members_->data), value, indent + 2);
  } else if (member.type_id_ == t::ROS_TYPE_STRING) {
    std::printf(" ");
    print_string(*static_cast<const std::string *>(value));
    std::printf("\n");
  } else if (member.type_id_ == t::ROS_TYPE_WSTRING) {
    std::printf(" ");
    print_wstring(*static_cast<const std::u16string *>(value));
    std::printf("\n");
  } else {
    std::printf(" ");
    print_primitive(member.type_id_, value);
    std::printf("\n");
  }
}

void print_array(const MessageMember & member, const void * field, int indent)
{
  namespace t = rosidl_typesupport_introspection_cpp;
  if (member.size_function == nullptr) {
    std::printf(" (array without accessors)\n");
    return;
  }
  const size_t size = member.size_function(field);
  if (size == 0) {
    std::printf(" []\n");
    return;
  }
  const size_t shown = size < kMaxElements ? size : kMaxElements;
  const bool nested = member.type_id_ == t::ROS_TYPE_MESSAGE;
  const bool text = member.type_id_ == t::ROS_TYPE_STRING || member.type_id_ == t::ROS_TYPE_WSTRING;

  if (!nested && !text) {
    // Numbers and booleans on one line.  fetch_function copies an element
    // out, which also works for std::vector<bool>.
    std::printf(" [");
    for (size_t i = 0; i < shown; ++i) {
      alignas(16) unsigned char element[16] = {0};
      if (member.fetch_function != nullptr) {
        member.fetch_function(field, i, element);
        print_primitive(member.type_id_, element);
      } else {
        std::printf("?");
      }
      std::printf("%s", i + 1 < shown ? ", " : "");
    }
    if (shown < size) {
      std::printf(", ... %zu more", size - shown);
    }
    std::printf("]\n");
    return;
  }

  std::printf("\n");
  for (size_t i = 0; i < shown; ++i) {
    const void * element =
      member.get_const_function != nullptr ? member.get_const_function(field, i) : nullptr;
    std::printf("%*s-", indent, "");
    if (element == nullptr) {
      std::printf(" ?\n");
    } else if (nested) {
      std::printf("\n");
      print_message(static_cast<const MessageMembers *>(member.members_->data), element, indent + 4);
    } else if (member.type_id_ == t::ROS_TYPE_STRING) {
      std::printf(" ");
      print_string(*static_cast<const std::string *>(element));
      std::printf("\n");
    } else {
      std::printf(" ");
      print_wstring(*static_cast<const std::u16string *>(element));
      std::printf("\n");
    }
  }
  if (shown < size) {
    std::printf("%*s# ... %zu more\n", indent, "", size - shown);
  }
}

void print_message(const MessageMembers * members, const void * message, int indent)
{
  for (uint32_t i = 0; i < members->member_count_; ++i) {
    const MessageMember & member = members->members_[i];
    const void * field = static_cast<const uint8_t *>(message) + member.offset_;
    std::printf("%*s%s:", indent, "", member.name_);
    if (member.is_array_) {
      print_array(member, field, indent);
    } else {
      print_value(member, field, indent);
    }
  }
}

// ── helpers ───────────────────────────────────────────────────────────────

std::string env(const char * name)
{
  const char * value = nullptr;
  if (rcutils_get_env(name, &value) != nullptr || value == nullptr) {
    return "";
  }
  return value;
}

void spin_for(const rclcpp::Node::SharedPtr & node, std::chrono::milliseconds time)
{
  const auto deadline = std::chrono::steady_clock::now() + time;
  while (rclcpp::ok() && std::chrono::steady_clock::now() < deadline) {
    rclcpp::spin_some(node);
    std::this_thread::sleep_for(10ms);
  }
}

std::string join(const std::vector<std::string> & items)
{
  std::string out;
  for (const auto & item : items) {
    out += (out.empty() ? "" : ", ") + item;
  }
  return out;
}

struct Options
{
  std::vector<std::string> words;   // everything that is not an option
  long count = -1;                  // -n
  double wait = 2.0;                // -w
};

// ── commands ──────────────────────────────────────────────────────────────

int node_list(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  spin_for(node, std::chrono::milliseconds(static_cast<long>(options.wait * 1000)));
  const std::string self = node->get_fully_qualified_name();
  for (const auto & name : node->get_node_names()) {
    if (name != self) {
      std::printf("%s\n", name.c_str());
    }
  }
  return 0;
}

int topic_list(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  spin_for(node, std::chrono::milliseconds(static_cast<long>(options.wait * 1000)));
  for (const auto & entry : node->get_topic_names_and_types()) {
    std::printf(
      "%s [%s]  %zu publisher(s), %zu subscriber(s)\n",
      entry.first.c_str(), join(entry.second).c_str(),
      node->count_publishers(entry.first), node->count_subscribers(entry.first));
  }
  return 0;
}

int service_list(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  spin_for(node, std::chrono::milliseconds(static_cast<long>(options.wait * 1000)));
  const std::string own = std::string(node->get_fully_qualified_name()) + "/";
  for (const auto & entry : node->get_service_names_and_types()) {
    if (entry.first.compare(0, own.size(), own) != 0) {
      std::printf("%s [%s]\n", entry.first.c_str(), join(entry.second).c_str());
    }
  }
  return 0;
}

int topic_echo(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  if (options.words.size() < 3) {
    std::fprintf(stderr, "usage: roc topic echo <topic> [type] [-n count]\n");
    return 2;
  }
  const std::string topic =
    node->get_node_topics_interface()->resolve_topic_name(options.words[2]);
  std::string type = options.words.size() > 3 ? options.words[3] : "";

  // Without a type on the command line, wait for the topic to show up.
  for (int i = 0; type.empty() && rclcpp::ok() && i < 3000; ++i) {
    const auto topics = node->get_topic_names_and_types();
    const auto found = topics.find(topic);
    if (found != topics.end() && !found->second.empty()) {
      type = found->second.front();
      break;
    }
    if (i == 100) {
      std::fprintf(stderr, "waiting for %s ...\n", topic.c_str());
    }
    spin_for(node, 20ms);
  }
  if (type.empty()) {
    std::fprintf(stderr, "roc: %s did not appear\n", topic.c_str());
    return 1;
  }

  const auto introspection_library =
    load_typesupport(type, "rosidl_typesupport_introspection_cpp");
  const rosidl_message_type_support_t * introspection = rclcpp::get_message_typesupport_handle(
    type, "rosidl_typesupport_introspection_cpp", *introspection_library);
  const auto * members = static_cast<const MessageMembers *>(introspection->data);

  // Match what the publishers offer, so that best-effort sensor topics and
  // latched topics both come through.
  rclcpp::QoS qos(10);
  bool all_reliable = true;
  bool all_latched = true;
  const auto publishers = node->get_publishers_info_by_topic(topic);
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

  long received = 0;
  rclcpp::SerializationBase serialization(introspection);
  auto callback =
    [&](std::shared_ptr<rclcpp::SerializedMessage> serialized) {
      std::vector<uint8_t> storage(members->size_of_);
      members->init_function(storage.data(), rosidl_runtime_cpp::MessageInitialization::ALL);
      try {
        serialization.deserialize_message(serialized.get(), storage.data());
        print_message(members, storage.data(), 0);
        std::printf("---\n");
        std::fflush(stdout);
        ++received;
      } catch (const std::exception & error) {
        std::fprintf(stderr, "roc: cannot read a message on %s: %s\n", topic.c_str(), error.what());
      }
      members->fini_function(storage.data());
    };

  rclcpp::SubscriptionOptionsWithAllocator<std::allocator<void>> subscription_options;
  rclcpp::AnySubscriptionCallback<rclcpp::SerializedMessage, std::allocator<void>> any_callback(
    *subscription_options.get_allocator());
  any_callback.set(callback);
  auto subscription = std::make_shared<rclcpp::GenericSubscription>(
    node->get_node_base_interface().get(),
    load_typesupport(type, "rosidl_typesupport_cpp"),
    topic, type, qos, any_callback, subscription_options);
  node->get_node_topics_interface()->add_subscription(subscription, nullptr);

  while (rclcpp::ok() && (options.count < 0 || received < options.count)) {
    rclcpp::spin_some(node);
    std::this_thread::sleep_for(5ms);
  }
  return 0;
}

int topic_pub(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  if (options.words.size() < 4) {
    std::fprintf(stderr, "usage: roc topic pub <topic> <text> [-n count]\n");
    return 2;
  }
  auto publisher = node->create_publisher<std_msgs::msg::String>(options.words[2], 10);
  std_msgs::msg::String message;
  message.data = options.words[3];
  for (long sent = 0; rclcpp::ok() && (options.count < 0 || sent < options.count); ++sent) {
    publisher->publish(message);
    std::printf(
      "published to %s (%zu subscriber(s))\n",
      publisher->get_topic_name(), publisher->get_subscription_count());
    std::fflush(stdout);
    spin_for(node, 1s);
  }
  return 0;
}

int doctor(const rclcpp::Node::SharedPtr & node, const Options & options)
{
  const auto context = rclcpp::contexts::get_global_default_context();
  const rcl_init_options_t * init_options =
    rcl_context_get_init_options(context->get_rcl_context().get());
  // The accessor takes a non-const pointer; this only reads.
  const rmw_init_options_t * rmw_options =
    rcl_init_options_get_rmw_init_options(const_cast<rcl_init_options_t *>(init_options));
  const std::string range = rcl_automatic_discovery_range_to_string(
    rmw_options->discovery_options.automatic_discovery_range);
  const std::string range_env = env("ROS_AUTOMATIC_DISCOVERY_RANGE");
  const std::string uri = env("CYCLONEDDS_URI");

  std::printf("ROC %s\n", ROC_VERSION);
  std::printf("middleware        %s\n", rmw_get_implementation_identifier());
  std::printf("domain            %zu\n", context->get_domain_id());
  std::printf(
    "discovery range   %s (%s)\n",
    range.substr(std::strlen("RMW_AUTOMATIC_DISCOVERY_RANGE_")).c_str(),
    range_env.empty() ? "build default" : "from ROS_AUTOMATIC_DISCOVERY_RANGE");
  std::printf("CYCLONEDDS_URI    %s\n", uri.empty() ? "not set" : uri.c_str());

  // Self test: a message through the middleware and back.
  int heard = 0;
  const std::string topic = std::string("_roc_doctor/") + node->get_name();
  auto publisher = node->create_publisher<std_msgs::msg::String>(topic, 10);
  auto subscription = node->create_subscription<std_msgs::msg::String>(
    topic, 10, [&](std_msgs::msg::String::ConstSharedPtr) {++heard;});
  std_msgs::msg::String message;
  message.data = "self test";
  for (int i = 0; i < 100 && heard == 0 && rclcpp::ok(); ++i) {
    publisher->publish(message);
    spin_for(node, 50ms);
  }
  std::printf("self test         %s\n", heard > 0 ? "ok" : "FAILED: nothing came back");

  spin_for(node, std::chrono::milliseconds(static_cast<long>(options.wait * 1000)));
  const std::string self = node->get_fully_qualified_name();
  std::vector<std::string> others;
  for (const auto & name : node->get_node_names()) {
    if (name != self) {
      others.push_back(name);
    }
  }
  std::printf("other nodes       %zu%s%s\n", others.size(), others.empty() ? "" : ": ", join(others).c_str());
  return heard > 0 ? 0 : 1;
}

void usage()
{
  std::fprintf(
    stderr,
    "usage: roc <command> [options]\n"
    "  doctor                      settings of this process and a self test\n"
    "  node list                   nodes on the graph\n"
    "  topic list                  topics, types, publishers, subscribers\n"
    "  topic echo <topic> [type]   print messages as they arrive\n"
    "  topic pub <topic> <text>    publish a std_msgs/msg/String once a second\n"
    "  service list                services and their types\n"
    "  osc [options]               Open Sound Control <-> topics; roc osc --help\n"
    "  printer --simulate          a live path to a simulated 3D printer;\n"
    "                              roc printer --help\n"
    "options:\n"
    "  -n <count>     echo, pub: stop after this many messages\n"
    "  -w <seconds>   list, doctor: how long to look at the graph (default 2)\n");
}

}  // namespace

int main(int argc, char ** argv)
{
  const std::vector<std::string> arguments = rclcpp::init_and_remove_ros_arguments(argc, argv);

  // "roc osc" and "roc printer" have options of their own.
  if (arguments.size() > 1 && (arguments[1] == "osc" || arguments[1] == "printer")) {
    const std::vector<std::string> rest(arguments.begin() + 2, arguments.end());
    int result = 1;
    try {
      result = arguments[1] == "osc" ?
        roc::tool::run_osc_bridge(rest) : roc::tool::run_printer(rest);
    } catch (const std::exception & error) {
      std::fprintf(stderr, "roc %s: %s\n", arguments[1].c_str(), error.what());
    }
    rclcpp::shutdown();
    return result;
  }

  Options options;
  for (size_t i = 1; i < arguments.size(); ++i) {
    if ((arguments[i] == "-n" || arguments[i] == "-w") && i + 1 < arguments.size()) {
      char * end = nullptr;
      const double value = std::strtod(arguments[i + 1].c_str(), &end);
      if (end == arguments[i + 1].c_str() || *end != '\0' || value < 0 || value > 1e9) {
        std::fprintf(stderr, "roc: '%s' is not a number\n", arguments[i + 1].c_str());
        rclcpp::shutdown();
        return 2;
      }
      if (arguments[i] == "-n") {
        options.count = static_cast<long>(value);
      } else {
        options.wait = value;
      }
      ++i;
    } else {
      options.words.push_back(arguments[i]);
    }
  }

  const std::string first = options.words.size() > 0 ? options.words[0] : "";
  const std::string second = options.words.size() > 1 ? options.words[1] : "";
  int result = 2;
  try {
    // A name per process, so two tools at once do not collide on the graph.
    auto node = std::make_shared<rclcpp::Node>(
      "roc_tool_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count() % 100000000));
    if (first == "doctor") {
      result = doctor(node, options);
    } else if (first == "node" && second == "list") {
      result = node_list(node, options);
    } else if (first == "topic" && second == "list") {
      result = topic_list(node, options);
    } else if (first == "topic" && second == "echo") {
      result = topic_echo(node, options);
    } else if (first == "topic" && second == "pub") {
      result = topic_pub(node, options);
    } else if (first == "service" && second == "list") {
      result = service_list(node, options);
    } else {
      usage();
    }
  } catch (const std::exception & error) {
    std::fprintf(stderr, "roc: %s\n", error.what());
    result = 1;
  }
  rclcpp::shutdown();
  return result;
}
