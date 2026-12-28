// hello_roc.cpp
//
// The smallest complete ROC program: one node that says hello on /chatter
// and listens to the same topic.  It exits with 0 once it has heard itself,
// which makes it usable as an install check.
//
// ROC keeps discovery on this machine unless ROS_AUTOMATIC_DISCOVERY_RANGE
// is set to SUBNET.  A stock ROS 2 Jazzy shell on the same machine sees
// /chatter when it runs with ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST.

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

using namespace std::chrono_literals;

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rclcpp::Node>("hello_roc");

  int heard = 0;
  auto publisher = node->create_publisher<std_msgs::msg::String>("chatter", 10);
  auto subscription = node->create_subscription<std_msgs::msg::String>(
    "chatter", 10,
    [&](std_msgs::msg::String::ConstSharedPtr message) {
      RCLCPP_INFO(node->get_logger(), "heard: %s", message->data.c_str());
      ++heard;
    });

  int count = 0;
  auto timer = node->create_wall_timer(
    200ms, [&]() {
      std_msgs::msg::String message;
      message.data = "hello from ROC " + std::to_string(count++);
      publisher->publish(message);
    });

  const auto deadline = std::chrono::steady_clock::now() + 30s;
  while (rclcpp::ok() && heard < 3 && std::chrono::steady_clock::now() < deadline) {
    rclcpp::spin_some(node);
    std::this_thread::sleep_for(10ms);
  }
  rclcpp::shutdown();

  if (heard < 3) {
    std::fprintf(stderr, "hello_roc: heard %d of 3 messages\n", heard);
    return 1;
  }
  std::printf("hello_roc: ok\n");
  return 0;
}
