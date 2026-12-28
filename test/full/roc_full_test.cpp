// roc_full_test.cpp
//
// One executable, several roles.  Each test starts two roles as separate
// processes (see run_pair.cmake), so everything they exchange has crossed
// the DDS wire: discovery, CDR serialization, QoS matching.
//
//   talker / listener              std_msgs/String, 8 kB payloads, graph check
//   add_server / add_client        example_interfaces/srv/AddTwoInts
//   fib_server / fib_client        example_interfaces/action/Fibonacci
//   param_server / param_client    parameter services of a remote node
//   lifecycle_node / lifecycle_client   managed node driven over services
//
// One role runs alone:
//
//   range <LOCALHOST|SUBNET|OFF|SYSTEM_DEFAULT>
//                                  the discovery range this process runs with
//
// Two more roles take arguments and are meant for trying ROC against other
// ROS 2 nodes by hand:
//
//   say  <topic> <text> [count]    publish std_msgs/String
//   hear <topic> [count]           print std_msgs/String as it arrives
//
// A role returns 0 only if it saw everything it expected.  Logs go to
// stderr; stdout stays empty because the pair runs as a pipeline.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "example_interfaces/action/fibonacci.hpp"
#include "example_interfaces/srv/add_two_ints.hpp"
#include "lifecycle_msgs/msg/state.hpp"
#include "lifecycle_msgs/msg/transition.hpp"
#include "lifecycle_msgs/srv/change_state.hpp"
#include "lifecycle_msgs/srv/get_state.hpp"
#include "rcl/context.h"
#include "rcl/discovery_options.h"
#include "rcl/init_options.h"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "rclcpp_lifecycle/lifecycle_node.hpp"
#include "std_msgs/msg/string.hpp"

using namespace std::chrono_literals;
using NodeBase = rclcpp::node_interfaces::NodeBaseInterface;

namespace
{

const char * const kTopic = "/roc_test/chatter";
const char * const kService = "/roc_test/add_two_ints";
const char * const kAction = "/roc_test/fibonacci";
const int kMessages = 20;

#define FAIL(...) \
  do { \
    std::fprintf(stderr, "FAIL: " __VA_ARGS__); \
    std::fprintf(stderr, "\n"); \
    return 1; \
  } while (0)

// 8 kB of text per message: strings and lengths the wire has to carry
// as data, not as a pointer or a fixed-size block.
std::string payload(int index)
{
  std::string text = "roc message " + std::to_string(index) + " ";
  text.append(8000, static_cast<char>('a' + (index % 26)));
  return text;
}

// Spins one node until done() is true.  Returns false on timeout.
bool spin_until(
  const NodeBase::SharedPtr & node, std::chrono::milliseconds timeout,
  const std::function<bool()> & done)
{
  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(node);
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (rclcpp::ok() && !done()) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    executor.spin_once(20ms);
  }
  return rclcpp::ok();
}

void spin_for(const NodeBase::SharedPtr & node, std::chrono::milliseconds time)
{
  spin_until(node, time, [] {return false;});
}

template<typename FutureT>
bool wait_for(
  const rclcpp::Node::SharedPtr & node, FutureT & future,
  std::chrono::milliseconds timeout)
{
  return rclcpp::spin_until_future_complete(node, future, timeout) ==
         rclcpp::FutureReturnCode::SUCCESS;
}

// ── topics ────────────────────────────────────────────────────────────────

rclcpp::QoS chatter_qos()
{
  return rclcpp::QoS(rclcpp::KeepLast(kMessages)).reliable().transient_local();
}

int talker()
{
  auto node = std::make_shared<rclcpp::Node>("roc_talker");
  auto publisher =
    node->create_publisher<std_msgs::msg::String>(kTopic, chatter_qos());
  const auto base = node->get_node_base_interface();

  if (!spin_until(base, 40s, [&] {return publisher->get_subscription_count() > 0;})) {
    FAIL("talker: no subscriber appeared");
  }
  for (int i = 0; i < kMessages; ++i) {
    std_msgs::msg::String message;
    message.data = payload(i);
    publisher->publish(message);
    spin_for(base, 20ms);
  }
  // Stay until the listener has left, so it can still see this node in the
  // graph and reliable delivery can complete.
  spin_until(base, 30s, [&] {return publisher->get_subscription_count() == 0;});
  return 0;
}

int listener()
{
  auto node = std::make_shared<rclcpp::Node>("roc_listener");
  const auto base = node->get_node_base_interface();
  int received = 0;
  int corrupt = 0;
  auto subscription = node->create_subscription<std_msgs::msg::String>(
    kTopic, chatter_qos(),
    [&](std_msgs::msg::String::ConstSharedPtr message) {
      if (message->data != payload(received)) {
        ++corrupt;
      }
      ++received;
    });

  if (!spin_until(base, 60s, [&] {return received >= kMessages;})) {
    FAIL("listener: got %d of %d messages", received, kMessages);
  }
  if (corrupt != 0) {
    FAIL("listener: %d messages arrived with the wrong content", corrupt);
  }

  // The ROS graph must show the remote node and the topic with its type.
  bool topic_seen = false;
  bool node_seen = false;
  spin_until(
    base, 10s, [&] {
      const auto topics = node->get_topic_names_and_types();
      const auto found = topics.find(kTopic);
      topic_seen = found != topics.end() &&
      std::find(found->second.begin(), found->second.end(), "std_msgs/msg/String") !=
      found->second.end();
      const auto names = node->get_node_names();
      node_seen = std::find(names.begin(), names.end(), "/roc_talker") != names.end();
      return topic_seen && node_seen;
    });
  if (!topic_seen) {
    FAIL("listener: %s with type std_msgs/msg/String is not in the graph", kTopic);
  }
  if (!node_seen) {
    FAIL("listener: /roc_talker is not in the graph");
  }
  if (node->count_publishers(kTopic) != 1) {
    FAIL("listener: expected exactly one publisher on %s", kTopic);
  }
  return 0;
}

// ── services ──────────────────────────────────────────────────────────────

using AddTwoInts = example_interfaces::srv::AddTwoInts;
const int kRequests = 3;

int add_server()
{
  auto node = std::make_shared<rclcpp::Node>("roc_add_server");
  const auto base = node->get_node_base_interface();
  int handled = 0;
  auto service = node->create_service<AddTwoInts>(
    kService,
    [&](const std::shared_ptr<AddTwoInts::Request> request,
    std::shared_ptr<AddTwoInts::Response> response) {
      response->sum = request->a + request->b;
      ++handled;
    });
  if (!spin_until(base, 60s, [&] {return handled >= kRequests;})) {
    FAIL("add_server: handled %d of %d requests", handled, kRequests);
  }
  spin_for(base, 500ms);  // let the last response leave
  return 0;
}

int add_client()
{
  auto node = std::make_shared<rclcpp::Node>("roc_add_client");
  auto client = node->create_client<AddTwoInts>(kService);
  if (!client->wait_for_service(40s)) {
    FAIL("add_client: service %s did not appear", kService);
  }
  for (int i = 0; i < kRequests; ++i) {
    auto request = std::make_shared<AddTwoInts::Request>();
    request->a = 40000000000LL + i;  // needs all 64 bits
    request->b = 2;
    auto future = client->async_send_request(request);
    if (!wait_for(node, future, 15s)) {
      FAIL("add_client: no response to request %d", i);
    }
    const auto sum = future.get()->sum;
    if (sum != request->a + request->b) {
      FAIL("add_client: wrong sum %lld", static_cast<long long>(sum));
    }
  }
  return 0;
}

// ── actions ───────────────────────────────────────────────────────────────

using Fibonacci = example_interfaces::action::Fibonacci;

int fib_server()
{
  using GoalHandle = rclcpp_action::ServerGoalHandle<Fibonacci>;
  auto node = std::make_shared<rclcpp::Node>("roc_fib_server");
  const auto base = node->get_node_base_interface();
  std::atomic<bool> finished{false};
  std::vector<std::thread> workers;

  auto server = rclcpp_action::create_server<Fibonacci>(
    node, kAction,
    [](const rclcpp_action::GoalUUID &, std::shared_ptr<const Fibonacci::Goal> goal) {
      return goal->order > 40 ?
             rclcpp_action::GoalResponse::REJECT :
             rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
    },
    [](const std::shared_ptr<GoalHandle>) {
      return rclcpp_action::CancelResponse::ACCEPT;
    },
    [&](const std::shared_ptr<GoalHandle> goal_handle) {
      workers.emplace_back(
        [&finished, goal_handle] {
          auto feedback = std::make_shared<Fibonacci::Feedback>();
          auto & sequence = feedback->sequence;
          sequence = {0, 1};
          const int order = goal_handle->get_goal()->order;
          for (int i = 1; i < order; ++i) {
            sequence.push_back(sequence[i] + sequence[i - 1]);
            goal_handle->publish_feedback(feedback);
            std::this_thread::sleep_for(20ms);
          }
          auto result = std::make_shared<Fibonacci::Result>();
          result->sequence = sequence;
          goal_handle->succeed(result);
          finished = true;
        });
    });

  const bool ok = spin_until(base, 60s, [&] {return finished.load();});
  spin_for(base, 1500ms);  // serve the result request
  for (auto & worker : workers) {
    worker.join();
  }
  if (!ok) {
    FAIL("fib_server: no goal was completed");
  }
  return 0;
}

int fib_client()
{
  using GoalHandle = rclcpp_action::ClientGoalHandle<Fibonacci>;
  auto node = std::make_shared<rclcpp::Node>("roc_fib_client");
  auto client = rclcpp_action::create_client<Fibonacci>(node, kAction);
  if (!client->wait_for_action_server(40s)) {
    FAIL("fib_client: action server %s did not appear", kAction);
  }

  Fibonacci::Goal goal;
  goal.order = 8;
  std::atomic<int> feedback_count{0};
  rclcpp_action::Client<Fibonacci>::SendGoalOptions options;
  options.feedback_callback =
    [&](GoalHandle::SharedPtr, const std::shared_ptr<const Fibonacci::Feedback>) {
      ++feedback_count;
    };

  auto goal_future = client->async_send_goal(goal, options);
  if (!wait_for(node, goal_future, 15s)) {
    FAIL("fib_client: no answer to the goal request");
  }
  auto goal_handle = goal_future.get();
  if (!goal_handle) {
    FAIL("fib_client: goal was rejected");
  }
  auto result_future = client->async_get_result(goal_handle);
  if (!wait_for(node, result_future, 30s)) {
    FAIL("fib_client: no result");
  }
  const auto wrapped = result_future.get();
  if (wrapped.code != rclcpp_action::ResultCode::SUCCEEDED) {
    FAIL("fib_client: goal did not succeed");
  }
  const std::vector<int32_t> expected = {0, 1, 1, 2, 3, 5, 8, 13, 21};
  if (wrapped.result->sequence != expected) {
    FAIL("fib_client: wrong sequence (%zu elements)", wrapped.result->sequence.size());
  }
  if (feedback_count.load() < 1) {
    FAIL("fib_client: no feedback arrived");
  }
  return 0;
}

// ── parameters ────────────────────────────────────────────────────────────

int param_server()
{
  auto node = std::make_shared<rclcpp::Node>("roc_param_server");
  node->declare_parameter("speed", 1.5);
  node->declare_parameter("label", std::string("roc"));
  node->declare_parameter("done", false);
  const auto base = node->get_node_base_interface();
  if (!spin_until(base, 60s, [&] {return node->get_parameter("done").as_bool();})) {
    FAIL("param_server: the client never finished");
  }
  spin_for(base, 500ms);
  if (node->get_parameter("speed").as_double() != 2.5) {
    FAIL("param_server: speed was not changed by the client");
  }
  return 0;
}

int param_client()
{
  auto node = std::make_shared<rclcpp::Node>("roc_param_client");
  auto remote = std::make_shared<rclcpp::SyncParametersClient>(node, "roc_param_server");
  if (!remote->wait_for_service(40s)) {
    FAIL("param_client: parameter services did not appear");
  }
  if (remote->get_parameter<double>("speed") != 1.5) {
    FAIL("param_client: wrong initial speed");
  }
  if (remote->get_parameter<std::string>("label") != "roc") {
    FAIL("param_client: wrong label");
  }
  auto results = remote->set_parameters({rclcpp::Parameter("speed", 2.5)});
  if (results.size() != 1 || !results[0].successful) {
    FAIL("param_client: set speed failed");
  }
  if (remote->get_parameter<double>("speed") != 2.5) {
    FAIL("param_client: speed did not change");
  }
  const auto listed = remote->list_parameters({}, 10);
  if (std::find(listed.names.begin(), listed.names.end(), "label") == listed.names.end()) {
    FAIL("param_client: list_parameters misses 'label'");
  }
  remote->set_parameters({rclcpp::Parameter("done", true)});
  return 0;
}

// ── lifecycle ─────────────────────────────────────────────────────────────

class ManagedNode : public rclcpp_lifecycle::LifecycleNode
{
public:
  using CallbackReturn =
    rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn;

  ManagedNode()
  : rclcpp_lifecycle::LifecycleNode("roc_lifecycle") {}

  CallbackReturn on_configure(const rclcpp_lifecycle::State &) override
  {
    return CallbackReturn::SUCCESS;
  }

  CallbackReturn on_activate(const rclcpp_lifecycle::State & state) override
  {
    LifecycleNode::on_activate(state);
    active = true;
    return CallbackReturn::SUCCESS;
  }

  std::atomic<bool> active{false};
};

int lifecycle_node()
{
  auto node = std::make_shared<ManagedNode>();
  const auto base = node->get_node_base_interface();
  if (!spin_until(base, 60s, [&] {return node->active.load();})) {
    FAIL("lifecycle_node: never activated");
  }
  spin_for(base, 2000ms);  // answer the client's get_state call
  return 0;
}

int lifecycle_client()
{
  using ChangeState = lifecycle_msgs::srv::ChangeState;
  using GetState = lifecycle_msgs::srv::GetState;
  auto node = std::make_shared<rclcpp::Node>("roc_lifecycle_client");
  auto change = node->create_client<ChangeState>("/roc_lifecycle/change_state");
  auto get = node->create_client<GetState>("/roc_lifecycle/get_state");
  if (!change->wait_for_service(40s) || !get->wait_for_service(10s)) {
    FAIL("lifecycle_client: lifecycle services did not appear");
  }
  for (uint8_t transition : {
      lifecycle_msgs::msg::Transition::TRANSITION_CONFIGURE,
      lifecycle_msgs::msg::Transition::TRANSITION_ACTIVATE})
  {
    auto request = std::make_shared<ChangeState::Request>();
    request->transition.id = transition;
    auto future = change->async_send_request(request);
    if (!wait_for(node, future, 15s) || !future.get()->success) {
      FAIL("lifecycle_client: transition %u failed", static_cast<unsigned>(transition));
    }
  }
  auto future = get->async_send_request(std::make_shared<GetState::Request>());
  if (!wait_for(node, future, 15s)) {
    FAIL("lifecycle_client: get_state did not answer");
  }
  const auto state = future.get()->current_state;
  if (state.id != lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE) {
    FAIL("lifecycle_client: node is '%s', expected active", state.label.c_str());
  }
  return 0;
}

// ── manual interop helpers ────────────────────────────────────────────────

int say(const std::vector<std::string> & args)
{
  if (args.size() < 4) {
    FAIL("usage: roc_full_test say <topic> <text> [count]");
  }
  const int count = args.size() > 4 ? std::stoi(args[4]) : 10;
  auto node = std::make_shared<rclcpp::Node>("roc_say");
  auto publisher = node->create_publisher<std_msgs::msg::String>(args[2], 10);
  const auto base = node->get_node_base_interface();
  if (!spin_until(base, 40s, [&] {return publisher->get_subscription_count() > 0;})) {
    FAIL("say: no subscriber on %s", args[2].c_str());
  }
  for (int i = 0; i < count; ++i) {
    std_msgs::msg::String message;
    message.data = args[3] + " " + std::to_string(i);
    publisher->publish(message);
    spin_for(base, 100ms);
  }
  spin_for(base, 500ms);
  return 0;
}

int hear(const std::vector<std::string> & args)
{
  if (args.size() < 3) {
    FAIL("usage: roc_full_test hear <topic> [count]");
  }
  const int count = args.size() > 3 ? std::stoi(args[3]) : 5;
  auto node = std::make_shared<rclcpp::Node>("roc_hear");
  int received = 0;
  auto subscription = node->create_subscription<std_msgs::msg::String>(
    args[2], 10,
    [&](std_msgs::msg::String::ConstSharedPtr message) {
      std::fprintf(stderr, "heard: %s\n", message->data.c_str());
      ++received;
    });
  if (!spin_until(node->get_node_base_interface(), 40s, [&] {return received >= count;})) {
    FAIL("hear: got %d of %d messages on %s", received, count, args[2].c_str());
  }
  return 0;
}

// ── discovery range ───────────────────────────────────────────────────────

// Reports the range the middleware was started with: the value of
// ROS_AUTOMATIC_DISCOVERY_RANGE, or the build's default when that is unset.
int range(const std::vector<std::string> & args)
{
  if (args.size() < 3) {
    FAIL("usage: roc_full_test range <LOCALHOST|SUBNET|OFF|SYSTEM_DEFAULT>");
  }
  const auto context = rclcpp::contexts::get_global_default_context();
  const rcl_init_options_t * options =
    rcl_context_get_init_options(context->get_rcl_context().get());
  if (options == nullptr) {
    FAIL("range: no init options on the context");
  }
  // The accessor takes a non-const pointer; this only reads.
  const rmw_init_options_t * rmw_options =
    rcl_init_options_get_rmw_init_options(const_cast<rcl_init_options_t *>(options));
  if (rmw_options == nullptr) {
    FAIL("range: no rmw init options");
  }
  const std::string actual = rcl_automatic_discovery_range_to_string(
    rmw_options->discovery_options.automatic_discovery_range);
  const std::string expected = "RMW_AUTOMATIC_DISCOVERY_RANGE_" + args[2];
  std::fprintf(stderr, "range: %s\n", actual.c_str());
  if (actual != expected) {
    FAIL("range: expected %s", expected.c_str());
  }
  return 0;
}

}  // namespace

int main(int argc, char ** argv)
{
  const std::map<std::string, int (*)()> roles = {
    {"talker", talker}, {"listener", listener},
    {"add_server", add_server}, {"add_client", add_client},
    {"fib_server", fib_server}, {"fib_client", fib_client},
    {"param_server", param_server}, {"param_client", param_client},
    {"lifecycle_node", lifecycle_node}, {"lifecycle_client", lifecycle_client},
  };
  // ROS arguments (--ros-args -r from:=to ...) are consumed by rclcpp.
  const std::vector<std::string> args =
    rclcpp::init_and_remove_ros_arguments(argc, argv);
  const std::string role = args.size() > 1 ? args[1] : "";
  const auto found = roles.find(role);
  if (found == roles.end() && role != "say" && role != "hear" && role != "range") {
    std::fprintf(stderr, "usage: roc_full_test <role>\nroles: say hear range");
    for (const auto & entry : roles) {
      std::fprintf(stderr, " %s", entry.first.c_str());
    }
    std::fprintf(stderr, "\n");
    rclcpp::shutdown();
    return 2;
  }
  int result = 1;
  try {
    if (role == "say") {
      result = say(args);
    } else if (role == "hear") {
      result = hear(args);
    } else if (role == "range") {
      result = range(args);
    } else {
      result = found->second();
    }
  } catch (const std::exception & error) {
    std::fprintf(stderr, "FAIL: %s: %s\n", role.c_str(), error.what());
  }
  rclcpp::shutdown();
  std::fprintf(stderr, "%s: %s\n", role.c_str(), result == 0 ? "ok" : "FAILED");
  return result;
}
