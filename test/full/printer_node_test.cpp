// printer_node_test.cpp — "roc printer" from the outside: a program that
// makes a vase wall while it is printed, pauses, goes on, and ends.
//
//   roc printer --simulate --allow-quit      (started by the test next to this)
//   printer_node_test run
//
// The timing here is that of the machine it runs on.  What must hold to the
// millisecond is in printer_unit_test.cpp.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"
#include "std_msgs/msg/string.hpp"

using namespace std::chrono_literals;
using Numbers = std_msgs::msg::Float64MultiArray;
using Text = std_msgs::msg::String;

static int failures = 0;

static void check(bool condition, const char * what)
{
  std::fprintf(stderr, "[printer_node_test] %-50s %s\n", what, condition ? "ok" : "FAILED");
  failures += condition ? 0 : 1;
}

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rclcpp::Node>("printer_node_test");
  std::string state;
  std::string messages;
  std::vector<double> status;
  auto state_in = node->create_subscription<Text>(
    "/printer/state", rclcpp::QoS(1).transient_local(),
    [&](Text::ConstSharedPtr message) {state = message->data;});
  auto message_in = node->create_subscription<Text>(
    "/printer/message", 100, [&](Text::ConstSharedPtr message) {messages += message->data + "\n";});
  auto status_in = node->create_subscription<Numbers>(
    "/printer/status", 10, [&](Numbers::ConstSharedPtr message) {status = message->data;});
  auto start = node->create_publisher<Numbers>("/printer/start", 1);
  auto path = node->create_publisher<Numbers>("/printer/path", 100);
  auto finish = node->create_publisher<Numbers>("/printer/finish", 1);
  auto stop = node->create_publisher<Numbers>("/printer/stop", 1);
  auto quit = node->create_publisher<Numbers>("/printer/quit", 1);

  const auto wait = [&](const std::function<bool()> & condition, std::chrono::milliseconds limit) {
      const auto deadline = std::chrono::steady_clock::now() + limit;
      while (rclcpp::ok() && std::chrono::steady_clock::now() < deadline) {
        rclcpp::spin_some(node);
        if (condition()) {
          return true;
        }
        std::this_thread::sleep_for(2ms);
      }
      return false;
    };
  const auto reaches = [&](const char * wanted, std::chrono::milliseconds limit) {
      return wait([&] {return state == wanted;}, limit);
    };
  int step = 0;
  const auto play = [&](int points) {
      for (int i = 0; i < points; ++i, ++step) {
        const double angle = step * 0.04;
        Numbers message;
        message.data = {60 + 15 * std::cos(angle), 60 + 15 * std::sin(angle),
          0.2 + 0.2 * angle / 6.2832, 0.08, 30};
        path->publish(message);
        wait([] {return false;}, 20ms);
      }
    };

  check(
    wait(
      [&] {
        return start->get_subscription_count() > 0 && path->get_subscription_count() > 0 &&
               finish->get_subscription_count() > 0 && stop->get_subscription_count() > 0 &&
               quit->get_subscription_count() > 0 && message_in->get_publisher_count() > 0 &&
               status_in->get_publisher_count() > 0;
      }, 20s), "the printer is on the graph");
  check(reaches("idle", 5s), "it starts idle, and a late program hears that");

  start->publish(Numbers());
  check(reaches("heating", 5s), "start heats");
  check(reaches("ready", 60s), "it gets ready");

  play(150);
  check(state == "printing", "it prints while the points come");
  check(reaches("holding", 10s), "it lifts when they stop");
  play(150);
  check(state == "printing", "it goes on when they come again");
  Numbers bad;
  bad.data = {200, 60, 1, 0.08, 30};
  path->publish(bad);
  bad.data = {1, 2, 3};
  path->publish(bad);
  // Two topics have no order between them: finish must not overtake the point.
  check(
    wait([&] {return messages.find("beside the bed") != std::string::npos;}, 5s),
    "it says what it refused");
  finish->publish(Numbers());
  check(reaches("idle", 30s), "finish ends it");
  check(wait([&] {return messages.find("simulation: ") != std::string::npos;}, 5s), "the report comes");
  check(messages.find("idle: finished") != std::string::npos, "it says that it finished");
  check(messages.find("1 pause(s)") != std::string::npos, "there was one pause");
  check(messages.find(" 0 collision(s)") != std::string::npos, "nothing hit the part");
  check(status.size() == 9 && status[7] > 250, "the status counts the points");

  start->publish(Numbers());
  check(reaches("heating", 5s), "it starts again");
  stop->publish(Numbers());
  check(reaches("idle", 20s), "stop ends it while heating");

  quit->publish(Numbers());
  wait([] {return false;}, 500ms);
  if (failures != 0) {
    std::fprintf(stderr, "%s", messages.c_str());
  }
  rclcpp::shutdown();
  return failures == 0 ? 0 : 1;
}
